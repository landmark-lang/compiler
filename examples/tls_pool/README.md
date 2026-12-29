# A TLS echo server with two warm event loops

Run the example from this directory with a Landmark SDK, libuv and OpenSSL 3. Set `LMK_HOME` to the SDK root. The example reads `local.pem` and `local.key` from the working directory. To create a temporary loopback identity in a fresh directory without existing keys, run the following commands.

```sh
openssl req -x509 -newkey rsa:2048 -nodes -days 1 \
  -subj /CN=localhost -addext subjectAltName=DNS:localhost \
  -keyout local.key -out local.pem
lmc build --debug
./build/debug/tls_pool
```

From a second terminal in the same directory, send one byte. The server echoes `x` and closes the TLS session.

```sh
printf x | openssl s_client -quiet -connect 127.0.0.1:18443 \
  -servername localhost -verify_hostname localhost -verify_return_error -CAfile local.pem
```

## Connection ownership

`runPool("127.0.0.1", 18443, 128, 0, 2)` selects the address, port, listen backlog, connection limit and worker count. Omitting the last argument starts two workers. Zero as the connection limit serves continuously. A positive limit counts completed sessions across the entire pool, including failed handshakes.

Each `Thread::start` creates an OS thread and event loop. The parent transfers the numeric address once at startup. Each worker loads its TLS configuration, opens its own `TcpListener` with `reusePort: true`, and accepts directly. The operating system distributes connections. On macOS the listeners in this process use separate handles for one kernel accept queue.

A worker reserves one of eight local permits before accepting and returns it when the handler exits. The `serve` function performs the handshake, echoes one byte and closes the session on the same loop. No accepted socket crosses a thread boundary.

A setup failure stops the other loops. In a finite run the last handler signals completion, allowing the parent to cancel idle accepts. The example has no signal handler or restart policy.
