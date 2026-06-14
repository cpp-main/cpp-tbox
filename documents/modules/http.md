# HTTP Service Module (http)

## What is it?

The http module provides lightweight HTTP server and client implementations, designed with reference to the Node.js Express middleware pattern. It features a concise interface and ease of use. It is intended to supplement service programs with the ability to expose RESTful APIs, rather than to replace mature HTTP servers like Apache/Nginx.

## Why do you need it?

In embedded devices or small service programs, you may need to provide simple HTTP APIs or web pages without introducing a heavyweight HTTP server. The http module allows C++ programs to serve HTTP directly, supporting middleware chain processing, route dispatching, file downloading, form uploading, and more.

## Header Files

```cpp
#include <tbox/http/server/server.h>                         //! HTTP server
#include <tbox/http/server/context.h>                        //! Request context
#include <tbox/http/server/middleware.h>                     //! Middleware base class
#include <tbox/http/server/middlewares/router_middleware.h>  //! Router middleware
#include <tbox/http/server/middlewares/file_downloader_middleware.h> //! File downloader middleware
#include <tbox/http/server/middlewares/form_data_middleware.h>       //! Form data middleware
#include <tbox/http/client/client.h>                         //! HTTP client
#include <tbox/http/request.h>                               //! HTTP request
#include <tbox/http/respond.h>                               //! HTTP response
#include <tbox/http/common.h>                                //! HTTP common definitions
#include <tbox/http/url.h>                                   //! URL parsing
```

## Core Classes and Interfaces

### Server — HTTP Server

| Method | Description |
|------|------|
| `Server(loop)` | Constructor |
| `initialize(bind_addr, backlog)` | Initialize with bind address |
| `use(handler)` | Add a request handler function |
| `use(middleware)` | Add a middleware |
| `start()` | Start the server |
| `stop()` | Stop the server |
| `cleanup()` | Cleanup |
| `setContextLogEnable(enable)` | Enable/disable detailed send/receive logs (for debugging) |

### Context — Request Context

| Method | Description |
|------|------|
| `ctx.req()` | Get the Request object |
| `ctx.res()` | Get the Respond object (cannot be used after done) |

### Request / Respond Structures

```cpp
struct Request {
    Method  method;      //! GET/POST/PUT/DELETE etc.
    HttpVer http_ver;    //! HTTP version
    Url::Path url;       //! Request path
    Headers headers;     //! Request headers
    std::string body;    //! Request body
};

struct Respond {
    HttpVer http_ver;
    StatusCode status_code;  //! 200/404/500 etc.
    Headers headers;
    std::string body;
};
```

### Middleware — Middleware Base Class

Middleware is the core of the Express pattern. Each middleware receives a Context and a NextFunc, and can either handle the request or call next() to pass it to the next middleware.

```cpp
class Middleware {
    virtual void handle(ContextSptr ctx, const NextFunc &next) = 0;
};
```

### RouterMiddleware — Router Middleware

Provides route dispatching similar to Express Router:

```cpp
RouterMiddleware router;
router.get("/", handler);      //! GET request
router.post("/api", handler);  //! POST request
router.put("/data", handler);  //! PUT request
router.del("/item", handler);  //! DELETE request
```

### FileDownloaderMiddleware — File Downloader Middleware

Supports file downloading, Range requests, ETag caching, and CORS, compatible with iOS AVPlayer video playback.

## Usage Examples

### Simplest HTTP Service

> Full example in `examples/http/server/simple/`

```cpp
#include <tbox/event/loop.h>
#include <tbox/event/signal_event.h>
#include <tbox/http/server/server.h>
#include <tbox/base/log.h>
#include <tbox/base/log_output.h>
#include <tbox/base/scope_exit.hpp>

using namespace tbox;
using namespace tbox::event;
using namespace tbox::http;
using namespace tbox::http::server;

int main() {
    LogOutput_Enable();

    auto sp_loop = Loop::New();
    SetScopeExitAction([sp_loop] { delete sp_loop; });

    Server srv(sp_loop);
    srv.initialize(network::SockAddr::FromString("0.0.0.0:12345"), 1);
    srv.start();

    //! Add request handler
    srv.use(
        [&](ContextSptr ctx, const NextFunc &next) {
            ctx->res().status_code = StatusCode::k200_OK;
            ctx->res().body = "Hello!";
        }
    );

    //! Listen for exit signal
    auto sp_sig = sp_loop->newSignalEvent();
    SetScopeExitAction([sp_sig] { delete sp_sig; });
    sp_sig->initialize(SIGINT, Event::Mode::kPersist);
    sp_sig->enable();
    sp_sig->setCallback([&] (int) { srv.stop(); sp_loop->exitLoop(); });

    sp_loop->runLoop();
    srv.cleanup();

    LogOutput_Disable();
    return 0;
}
```

### Route Dispatching

> Full example in `examples/http/server/router/`

```cpp
RouterMiddleware router;
srv.use(&router);

router
    .get("/", [](ContextSptr ctx, const NextFunc &next) {
        ctx->res().status_code = StatusCode::k200_OK;
        ctx->res().headers["Content-Type"] = "text/html; charset=UTF-8";
        ctx->res().body = "<h1>Home</h1>";
    })
    .get("/api/data", [](ContextSptr ctx, const NextFunc &next) {
        ctx->res().status_code = StatusCode::k200_OK;
        ctx->res().headers["Content-Type"] = "application/json";
        ctx->res().body = "{\"status\":\"ok\"}";
    })
    .post("/api/upload", [](ContextSptr ctx, const NextFunc &next) {
        //! Handle POST upload
        ctx->res().status_code = StatusCode::k200_OK;
    });
```

### Asynchronous Response

> Full example in `examples/http/server/async_respond/`

```cpp
srv.use(
    [&](ContextSptr ctx, const NextFunc &next) {
        //! Do not reply immediately, process asynchronously later
        ctx->res().status_code = StatusCode::k200_OK;

        //! Reply after completion in another thread
        tp.execute(
            [] { /* Background time-consuming operation */ },
            [ctx] { ctx->res().body = "async result"; /* Reply */ }
        );
    }
);
```

### File Downloading

> Full example in `examples/http/server/file_download/`

```cpp
FileDownloaderMiddleware file_dl;
file_dl.setRootPath("/data/files");  //! Set file root directory
srv.use(&file_dl);
```

### Form Upload

> Full example in `examples/http/server/form_data/`

```cpp
FormDataMiddleware form_data;
srv.use(&form_data);

router.post("/upload", [](ContextSptr ctx, const NextFunc &next) {
    //! Get uploaded file data
    auto files = ctx->req().headers;  //! Data processed by FormDataMiddleware
});
```

## Common Scenarios

1. **RESTful API**: Use RouterMiddleware to dispatch GET/POST/PUT/DELETE requests
2. **Static file serving**: Use FileDownloaderMiddleware to provide file downloads
3. **Asynchronous processing**: Receive a request without replying immediately, then respond asynchronously after background thread processing completes
4. **Middleware chain**: Multiple middleware process requests in sequence (e.g., logging -> authentication -> business logic)
5. **Video streaming**: FileDownloaderMiddleware supports Range requests, compatible with iOS AVPlayer

## Important Notes

1. **Middleware invocation order**: Middleware added via `use()` executes in the order it was added
2. **NextFunc**: Calling `next()` in a middleware passes the request to the next middleware; not calling next terminates the chain
3. **Context's res()**: You cannot use `res()` after calling `done()`
4. **File download security**: FileDownloaderMiddleware must be configured with the correct root directory to prevent path traversal attacks
5. **Thread safety**: HTTP request handling runs in the Loop thread; asynchronous operations must use runInLoop to return to the main thread

## Related Modules

- **event**: Server runs based on Loop
- **network**: HTTP connection management implemented via TcpServer/TcpAcceptor
- **eventx**: Asynchronous responses require ThreadPool
- **base**: Provides StatusCode, Method, and other definitions
