# HTTP 服务模块 (http)

## 是什么？

http 模块提供了轻量级 HTTP 服务器和客户端实现，设计参考了 Node.js Express 的中间件模式，接口简洁，使用方便。它旨在补全服务程序对外提供 RESTful API 的能力，而非取代 Apache/Nginx 等成熟 HTTP 服务器。

## 为什么需要它？

在嵌入式设备或小型服务程序中，需要提供简单的 HTTP API 或 Web 页面，但不想引入重量级 HTTP 服务器。http 模块让 C++ 程序能直接提供 HTTP 服务，支持中间件链式处理、路由分发、文件下载、表单上传等功能。

## 头文件

```cpp
#include <tbox/http/server/server.h>                         //! HTTP 服务端
#include <tbox/http/server/context.h>                        //! 请求上下文
#include <tbox/http/server/middleware.h>                     //! 中间件基类
#include <tbox/http/server/middlewares/router_middleware.h>  //! 路由中间件
#include <tbox/http/server/middlewares/file_downloader_middleware.h> //! 文件下载中间件
#include <tbox/http/server/middlewares/form_data_middleware.h>       //! 表单数据中间件
#include <tbox/http/client/client.h>                         //! HTTP 客户端
#include <tbox/http/request.h>                               //! HTTP 请求
#include <tbox/http/respond.h>                               //! HTTP 响应
#include <tbox/http/common.h>                                //! HTTP 公共定义
#include <tbox/http/url.h>                                   //! URL 解析
```

## 核心类与接口

### Server — HTTP 服务端

| 方法 | 说明 |
|------|------|
| `Server(loop)` | 构造 |
| `initialize(bind_addr, backlog)` | 初始化绑定地址 |
| `use(handler)` | 添加请求处理函数 |
| `use(middleware)` | 添加中间件 |
| `start()` | 启动服务 |
| `stop()` | 停止服务 |
| `cleanup()` | 清理 |
| `setContextLogEnable(enable)` | 启用/禁用详细收发日志（调试用） |

### Context — 请求上下文

| 方法 | 说明 |
|------|------|
| `ctx.req()` | 获取 Request 对象 |
| `ctx.res()` | 获取 Respond 对象（done 后不可再使用） |

### Request / Respond 结构

```cpp
struct Request {
    Method  method;      //! GET/POST/PUT/DELETE 等
    HttpVer http_ver;    //! HTTP 版本
    Url::Path url;       //! 请求路径
    Headers headers;     //! 请求头
    std::string body;    //! 请求体
};

struct Respond {
    HttpVer http_ver;
    StatusCode status_code;  //! 200/404/500 等
    Headers headers;
    std::string body;
};
```

### Middleware — 中间件基类

中间件是 Express 模式的核心。每个中间件接收 Context 和 NextFunc，可以选择处理请求或调用 next() 传递给下一个中间件。

```cpp
class Middleware {
    virtual void handle(ContextSptr ctx, const NextFunc &next) = 0;
};
```

### RouterMiddleware — 路由中间件

提供类似 Express Router 的路由分发：

```cpp
RouterMiddleware router;
router.get("/", handler);      //! GET 请求
router.post("/api", handler);  //! POST 请求
router.put("/data", handler);  //! PUT 请求
router.del("/item", handler);  //! DELETE 请求
```

### FileDownloaderMiddleware — 文件下载中间件

支持文件下载、Range 请求、ETag 缓存和 CORS，适配 iOS AVPlayer 视频播放。

## 使用示例

### 最简单的 HTTP 服务

> 完整示例见 `examples/http/server/simple/`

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

    //! 添加请求处理
    srv.use(
        [&](ContextSptr ctx, const NextFunc &next) {
            ctx->res().status_code = StatusCode::k200_OK;
            ctx->res().body = "Hello!";
        }
    );

    //! 监听退出信号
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

### 路由分发

> 完整示例见 `examples/http/server/router/`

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
        //! 处理 POST 上传
        ctx->res().status_code = StatusCode::k200_OK;
    });
```

### 异步响应

> 完整示例见 `examples/http/server/async_respond/`

```cpp
srv.use(
    [&](ContextSptr ctx, const NextFunc &next) {
        //! 不立即回复，稍后异步处理
        ctx->res().status_code = StatusCode::k200_OK;

        //! 在其它线程完成后回复
        tp.execute(
            [] { /* 后台耗时操作 */ },
            [ctx] { ctx->res().body = "async result"; /* 回复 */ }
        );
    }
);
```

### 文件下载

> 完整示例见 `examples/http/server/file_download/`

```cpp
FileDownloaderMiddleware file_dl;
file_dl.setRootPath("/data/files");  //! 设置文件根目录
srv.use(&file_dl);
```

### 表单上传

> 完整示例见 `examples/http/server/form_data/`

```cpp
FormDataMiddleware form_data;
srv.use(&form_data);

router.post("/upload", [](ContextSptr ctx, const NextFunc &next) {
    //! 获取上传的文件数据
    auto files = ctx->req().headers;  //! 通过 FormDataMiddleware 处理后的数据
});
```

## 常见场景

1. **RESTful API**：使用 RouterMiddleware 分发 GET/POST/PUT/DELETE 请求
2. **静态文件服务**：使用 FileDownloaderMiddleware 提供文件下载
3. **异步处理**：收到请求后不立即回复，在后台线程处理完成后异步响应
4. **中间件链**：多个中间件依次处理请求（如日志→认证→业务）
5. **视频流**：FileDownloaderMiddleware 支持 Range 请求，适配 iOS AVPlayer

## 注意事项

1. **中间件调用顺序**：`use()` 添加的中间件按添加顺序执行
2. **NextFunc**：中间件中调用 `next()` 才会将请求传递给下一个中间件；不调用 next 则终止链
3. **Context 的 res()**：调用 `done()` 后不可再使用 `res()`
4. **文件下载安全性**：FileDownloaderMiddleware 需正确设置根目录，防止路径遍历攻击
5. **线程安全**：HTTP 请求处理在 Loop 线程中执行，异步操作需通过 runInLoop 回到主线程

## 相关模块

- **event**：Server 基于 Loop 运行
- **network**：基于 TcpServer/TcpAcceptor 实现 HTTP 连接管理
- **eventx**：异步响应需要 ThreadPool
- **base**：提供 StatusCode、Method 等定义
