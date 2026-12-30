# HTTP and UDP on three worker threads

From this directory, run `lmc build --release -O3` and then `./build/release/port_sharing`. The example listens on loopback TCP and UDP port 18080. Change `serve(3, 18080)` in `src/main.lmk` to select a different worker count or port.

From another terminal, open fresh connections and send independent datagrams.

```sh
curl http://127.0.0.1:18080/hello
printf 'hello' | nc -u -w 1 127.0.0.1 18080
```

HTTP replies include the worker ID and request target. UDP replies contain the worker ID. The OS chooses which worker receives traffic. Consecutive messages can reach the same worker.

Every thread builds its own handler and libuv handles. HTTP uses `TcpListenOptions { reusePort: true }` and serves up to 64 clients per worker. Each UDP loop calls `bindShared` and replies with `sendTo`. A bind failure propagates to the parent and cancels the other worker loops.

The example returns plain text and closes after one request. Use `server.start(64, 1000)` to allow up to 1,000 HTTP/1.1 requests per connection. The same worker handles every request on a connection. To accept HTTP/2 prior knowledge on the same port, install libnghttp2 1.64 or newer and use `server.startDual(64, 1000)`. Try `curl --http2-prior-knowledge http://127.0.0.1:18080/hello` with an HTTP/2-enabled curl.
