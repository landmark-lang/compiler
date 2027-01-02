// Exercise the compiled server with an independent HTTP/2 implementation.
// This process owns the child, its ephemeral port and its shutdown signal.
const assert = require("node:assert/strict");
const { spawn } = require("node:child_process");
const { once } = require("node:events");
const fs = require("node:fs");
const net = require("node:net");
const tls = require("node:tls");
const http2 = require("node:http2");
const host = "127.0.0.1";
const credentials = { ca: fs.readFileSync("local.pem"), servername: "localhost" };

async function http1(port, secure) {
    async function exchange(parts, expectContinue = false, alpn = true) {
        const socket = secure
            ? tls.connect({ host, port, ...credentials, ALPNProtocols: alpn ? ["http/1.1"] : [] })
            : net.connect({ host, port });
        try {
            await once(socket, secure ? "secureConnect" : "connect");
            if (secure && alpn) assert.equal(socket.alpnProtocol, "http/1.1");
            socket.write(parts[0]);
            if (expectContinue) {
                const [interim] = await once(socket, "data");
                assert.equal(interim.toString(), "HTTP/1.1 100 Continue\r\n\r\n");
            }
            for (const part of parts.slice(1)) {
                await new Promise(resolve => setTimeout(resolve, 2));
                socket.write(part);
            }
            const chunks = [];
            for await (const chunk of socket) chunks.push(chunk);
            return Buffer.concat(chunks).toString();
        } finally {
            socket.destroy();
        }
    }
    const end = "Host: localhost\r\nConnection: close\r\n";
    const second = "GET /fast HTTP/1.1\r\n" + end + "\r\n";
    const response = await exchange([
        "POST /é?a=%2B+%26 HTTP/1.1\r\nHost: localhost\r\nX-Test: one\r\nx-TEST: two\r\nTransfer-Encoding: chunked\r\n\r",
        "\n3;key=\"test\"\r\na\0", "b\r\n1\r\nc\r\n0\r\nX-End: ok\r\n\r", "\n" + second
    ]);
    assert.match(response, /set-cookie: a=b\r\nset-cookie: c=d/);
    assert(response.includes("HTTP/1.1|POST|/é|+ &|localhost|one,two|ok|a\0bcHTTP/1.1 200 OK"));
    assert(response.endsWith("HTTP/1.1|GET|/fast|-|localhost||-|"));
    const cached = await exchange(["POST /cache?x=%2B HTTP/1.1\r\n" + end + "Content-Length: 5\r\n\r\na=A+B"]);
    assert(cached.endsWith("localhost|+|A B"), cached);
    assert((await exchange([second.replace("/fast", "/malformed?x=%")])).startsWith("HTTP/1.1 400"));
    // A literal trailing question mark starts an empty query. Later
    // question marks belong to the value, even in absolute-form targets.
    for (const [target, value] of [["/fast?", "-"], ["/fast?a=x?y", "x?y"]]) {
        const split = await exchange([second.replace("/fast", target)]);
        assert(split.endsWith(`HTTP/1.1|GET|/fast|${value}|localhost||-|`), split);
    }
    const absolute = await exchange([second.replace("/fast", "http://example.test/fast?a=1")]);
    assert(absolute.endsWith("HTTP/1.1|GET|/fast|1|example.test||-|"));
    const put = "PUT /echo HTTP/1.1\r\n" + end;
    const echo = await exchange([put + "Content-Length: 4\r\nExpect: 100-continue\r\n\r\n", "body"], true);
    assert(echo.startsWith("HTTP/1.1 201") && echo.endsWith("body"));
    for (const [path, data, value] of [["/form","a=a%3Db+c","a=b c"],["/json",'{"a":"ok"}',"ok"]]) {
        const out = await exchange([`POST ${path} HTTP/1.1\r\n${end}Content-Length: ${data.length}\r\n\r\n${data}`], false, false);
        assert(out.endsWith("\r\n\r\n" + value),out);
    }
    for (const [status, field] of [
        [400, "Content-Length: 1\r\nTransfer-Encoding: chunked"],
        [400, "Content-Length: 1\r\nContent-Length: 1"],
        [400, "Transfer-Encoding: gzip"],
        [400, "Content-Length : 0"],
        [400, "Host: duplicate"],
        [400, "X: a\r\n folded"],
        [413, "Content-Length: 1048577"],
        [417, "Expect: unknown"],
        [431, "X: " + "x".repeat(8200)]
    ]) {
        const out = await exchange([put + field + "\r\n\r\n" + second]);
        assert(out.startsWith("HTTP/1.1 " + status) && out.endsWith("Connection: close\r\n\r\n"),out);
    }
    for (const body of ["3\r\nabcXX","0\r\nHost: bad\r\n\r\n","-1\r\n","1;\r\n"]) {
        assert((await exchange([put + "Transfer-Encoding: chunked\r\n\r\n" + body])).startsWith("HTTP/1.1 400"));
    }
    const bad = await exchange([second.replace("/fast", "/bad")]);
    assert(bad.startsWith("HTTP/1.1 500") && !bad.includes("Injected"));
    const options = await exchange([second.replace("GET", "OPTIONS")]);
    assert(options.includes("204 No Content") && options.includes("allow: GET, HEAD, OPTIONS"));
    assert(!options.includes("Content-Length"));
    assert(options.includes("x-final: first\r\nx-final: OPTIONS") && !options.includes("x-layer: inner"));
    // Only POST on this path uses the rejection pipeline. Both protocol
    // writers must frame the replacement body returned by the first hook.
    const denied = await exchange(["POST /pages/edit HTTP/1.1\r\n" + end + "Content-Length: 0\r\n\r\n"]);
    assert(denied.startsWith("HTTP/1.1 403") && denied.endsWith("\r\n\r\ndenied"), denied);
    assert.match(denied, /content-length: 6\r\n/i);
    assert(denied.includes("x-final: POST"));
    for (const path of ["/pages", "/pages/edit", "/pages/escape", "/pages/", "/pages%2Fedit", "/pages//edit", "/è"]) {
        const out = await exchange([second.replace("/fast", path + "?a=check")]);
        assert(out.includes("HTTP/1.1|GET|" + path + "|check|"), out);
    }
    for (const path of ["/page", "/pages/e", "/pages/ed", "/pages/edit/"]) {
        const out = await exchange([second.replace("/fast", path)]);
        assert(out.startsWith(secure ? "HTTP/1.1 202" : "HTTP/1.1 404"), out);
    }
    const multi = await exchange([second.replace("/fast", "/pages").replace("GET", "OPTIONS")]);
    assert(multi.includes("allow: GET, POST, HEAD, OPTIONS"));
    const blocked = await exchange([second.replace("/fast", "/blocked")]);
    assert(blocked.startsWith("HTTP/1.1 403") && !blocked.includes("x-layer"));
    assert(blocked.includes("x-final: first\r\nx-final: GET"));
    const chained = await exchange([second]);
    assert(chained.includes("x-layer: inner\r\nx-layer: outer\r\nx-final: first\r\nx-final: GET"));
    assert.equal(chained.match(/x-final:/g).length, 2);
    assert((await exchange([second.replace("GET", "DELETE")])).startsWith(secure ? "HTTP/1.1 202" : "HTTP/1.1 405"));
    assert((await exchange([second.replace("/fast", "/absent")])).startsWith(secure ? "HTTP/1.1 202" : "HTTP/1.1 404"));
}

async function multiplex(port, secure) {
    const client = http2.connect(`${secure ? "https" : "http"}://${host}:${port}`, secure ? credentials : {});
    const settings = once(client, "remoteSettings");
    let admitted = 0;
    function request(path, method = "GET", body) {
        admitted++;
        const req = client.request({ ":path": path, ":method": method, ":authority": "localhost" });
        const response = once(req, "response");
        req.end(body);
        return response.then(async ([headers]) => {
            const chunks = [];
            for await (const chunk of req) chunks.push(chunk);
            return [headers, Buffer.concat(chunks)];
        });
    }
    try {
        assert.equal((await settings)[0].maxConcurrentStreams, 16);
        if (secure) assert.equal(client.alpnProtocol, "h2");
        const order = [];
        await Promise.all(["/slow", "/fast"].map(async path => {
            const [headers, body] = await request(path);
            assert.equal(headers[":status"], 200);
            assert.equal(headers.connection, undefined);
            assert.equal(headers["x-final"], "first, GET");
            assert.equal(headers["x-layer"], path === "/fast" ? "inner, outer" : "outer");
            assert.deepEqual(headers["set-cookie"], ["a=b", "c=d"]);
            assert.equal(body.toString(), `HTTP/2|GET|${path}|-|localhost||-|`);
            order.push(path);
        }));
        assert.deepEqual(order, ["/fast", "/slow"]);
        const [, cached] = await request("/cache?x=%2B", "POST", "a=A+B");
        assert.equal(cached.toString(), "localhost|+|A B");
        assert.equal((await request("/malformed?x=%"))[0][":status"], 400);
        const [miss, result] = await request("/other?x=1");
        assert.equal(miss[":status"], secure ? 202 : 404);
        assert.equal(miss["x-final"], "first, GET");
        const [denied, message] = await request("/pages/edit", "POST");
        assert.equal(denied[":status"], 403);
        assert.equal(denied["x-final"], "POST");
        assert.equal(message.toString(), "denied");
        if (secure) {
            assert.equal(result.toString(), "/other?x=1");
            const [delegated, payload] = await request("/delegated?a=value");
            assert.equal(delegated[":status"], 200);
            assert.equal(delegated["x-layer"], "outer");
            assert(payload.toString().includes("|GET|/delegated|value|"));
        }
        assert.equal((await request("/blocked"))[0][":status"], 403);
        const data = Buffer.alloc(230000, 255);
        data[1] = 0;
        const [headers, body] = await request("/echo", "PUT", data);
        assert.equal(headers[":status"], 201);
        assert.deepEqual(body, data);
        const [head, empty] = await request("/fast", "HEAD");
        assert.equal(head["x-layer"], "inner, outer");
        assert.equal(head["x-final"], "first, HEAD");
        assert(Number(head["content-length"]) > 0 && !empty.length);
        assert.equal((await request("/bad"))[0][":status"], 500);
        // Wait for the interim response before sending DATA, then append
        // trailing HEADERS. Neither the interim nor trailers are a new request.
        const event = client.request({
            ":path": "/inspect?a=one&a=two", ":method": "POST",
            ":authority": "localhost", expect: "100-continue"
        }, {waitForTrailers: true});
        admitted++;
        const final = once(event, "response");
        event.on("wantTrailers", () => event.sendTrailers({"x-end": "ok"}));
        const [interim] = await once(event, "headers");
        assert.equal(interim[":status"], 100);
        event.end("payload");
        assert.equal((await final)[0][":status"], 200);
        let inspected = "";
        for await (const chunk of event) inspected += chunk;
        assert.equal(inspected, "HTTP/2|POST|/inspect|one|localhost||ok|payload");

        // Reject an oversized declared body without waiting for the upload.
        const large = client.request({
            ":path": "/echo", ":method": "PUT", "content-length": "1048577"
        });
        admitted++;
        await once(large, "close");
        assert.equal(large.rstCode, http2.constants.NGHTTP2_CANCEL);
        const reset = client.request({ ":path": "/slow" });
        admitted++;
        reset.end();
        await new Promise(resolve => setTimeout(resolve, 20));
        reset.close(http2.constants.NGHTTP2_CANCEL);
        const goaway = once(client, "goaway");
        while (admitted < 128) {
            const n = Math.min(12, 128 - admitted);
            await Promise.all(Array.from({length:n}, async () => {
                assert.equal((await request("/fast"))[0][":status"], 200);
            }));
        }
        const [error, last] = await goaway;
        assert.equal(error, 0);
        assert.equal(last, 255);
    } finally {
        client.destroy();
    }
}

async function run(secure) {
    const env = { ...process.env, LMK_ARENA_STATS: "1", LMK_ARENA_SIZE: "1024" };
    if (secure) env.TEST_TLS = "1";
    else delete env.TEST_TLS;
    const child = spawn(process.argv[2], [], {env});
    const watchdog = setTimeout(() => { child.kill("SIGKILL"); throw Error("HTTP test timed out"); }, 15000);
    const exit = once(child, "close");
    let log = "";
    child.stderr.on("data", chunk => log += chunk);
    try {
        const [port] = await Promise.race([once(child.stdout,"data"), exit.then(() => {throw Error("Server exited before binding");})]);
        await http1(Number(port), secure);
        await multiplex(Number(port), secure);
    } finally {
        child.stdin.end();
        const [status] = await exit;
        clearTimeout(watchdog);
        assert.equal(status, 0, log);
        assert.doesNotMatch(log, /Sanitizer|runtime error:/);
        const reports = log.split("\n").filter(line => line.startsWith("Landmark arenas"));
        assert(reports.length >= 2 && reports.every(line => line.includes(" active=0 reserved=0 ")),log);
    }
}
run(false).then(() => run(true)).then(() => console.log("ok")).catch(e => { console.error(e); process.exit(1); });
