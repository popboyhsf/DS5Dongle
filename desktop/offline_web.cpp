#include "vendor/cpp-httplib/httplib.h"
#include "offline_web.h"
#include <shellapi.h>
#include "web_cache.h"
#include <memory>
#include <thread>

namespace {
struct Asset { const char* path; int id; const char* mime; };
constexpr Asset assets[] = {
#include "web_assets.inc"
};
std::unique_ptr<httplib::Server> server;
std::thread listener;
std::string authority;

void serve(const Asset& asset, httplib::Response& response) {
    auto module=GetModuleHandleW(nullptr);
    auto info=FindResourceW(module,MAKEINTRESOURCEW(asset.id),RT_RCDATA);
    if(!info) {response.status=500; return;}
    auto ptr=static_cast<const char*>(LockResource(LoadResource(module,info)));
    if(!ptr) {response.status=500; return;}
    const auto length=SizeofResource(module,info);
    response.set_content(ptr,length,asset.mime);
}
bool start(HWND owner, OsdSettings& settings) {
    server=std::make_unique<httplib::Server>();
    server->new_task_queue=[] {return new httplib::ThreadPool(2,4,16);};
    server->set_payload_max_length(1024);
    server->set_keep_alive_timeout(2);
    server->set_socket_options([](socket_t sock) {
        int enable=1;
        setsockopt(sock,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&enable),sizeof(enable));
    });
    // A stable loopback origin lets Chromium remember the user's WebHID grant.
    constexpr int port=38508;
    if(!server->bind_to_port("127.0.0.1",port)) {server.reset(); return false;}
    authority="127.0.0.1:"+std::to_string(port);
    server->set_default_headers({{"Cache-Control","no-store"},{"X-Content-Type-Options","nosniff"},
        {"Content-Security-Policy","frame-ancestors 'none'; connect-src 'self'; object-src 'none'"}});
    server->set_pre_routing_handler([](const httplib::Request& req,httplib::Response& res) {
        if(req.get_header_value("Host")!=authority) {
            res.status=403;
            return httplib::Server::HandlerResponse::Handled;
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });
    for (const auto& asset : upstream_assets()) {
        auto handler = [&asset, owner](const httplib::Request&, httplib::Response& res) {
            std::string content;
            if (!cached_web_content(asset, content)) {
                res.status = 503;
                res.set_content("首次配置需要联网从 ds5-0.8.awalol.eu.org 下载并校验网页。请检查网络和本机缓存目录权限后刷新重试。 RTSS 电量监测继续运行。", "text/plain; charset=utf-8");
                return;
            }
            if (std::string_view(asset.path) == "/index.html") {
                PostMessageW(owner, WM_APP + 4, 0, 0);
                content.insert(content.find("</head>"), "<link rel=\"stylesheet\" href=\"/rtss.css\"><script defer src=\"/rtss.js\"></script>");
                res.set_content(std::move(content), "text/html; charset=utf-8");
            } else res.set_content(std::move(content), asset.mime);
        };
        server->Get(asset.path, handler);
        if (std::string_view(asset.path) == "/index.html") server->Get("/", handler);
    }
    for(auto asset:assets)
        server->Get(asset.path,[asset](const auto&,auto& res){serve(asset,res);});
    server->Get("/api/rtss/template",[&settings](const auto&,auto& res) {
        res.set_content(to_utf8(settings.get()),"text/plain; charset=utf-8");
    });
    server->Post("/api/rtss/template",[&settings](const httplib::Request& req,httplib::Response& res) {
        if(req.get_header_value("Origin")!="http://"+authority || req.get_header_value("X-DS5-Settings")!="1") {
            res.status=403; return;
        }
        auto value=from_utf8(req.body);
        if((value.empty() && !req.body.empty()) || !settings.save(value)) {res.status=400; return;}
        res.status=204;
    });
    listener=std::thread([] {server->listen_after_bind();});
    return true;
}
}
void open_offline_config(HWND owner, OsdSettings& settings) {
    if(!server && !start(owner, settings)) {
        MessageBoxW(owner,L"无法打开本地配置端口 38508。请检查端口占用后再试。",L"DS5 Bridge Config",MB_ICONERROR);
        return;
    }
    const auto args=L"--app=http://"+std::wstring(authority.begin(),authority.end())+L"/";
    for(auto exe:{L"chrome.exe",L"msedge.exe"}) {
        SHELLEXECUTEINFOW launch{sizeof(launch)};
        launch.fMask=SEE_MASK_FLAG_NO_UI;
        launch.hwnd=owner;
        launch.lpFile=exe;
        launch.lpParameters=args.c_str();
        launch.nShow=SW_SHOWNORMAL;
        if(ShellExecuteExW(&launch)) return;
    }
    MessageBoxW(owner,L"请使用 Chrome 或 Edge 打开 http://127.0.0.1:38508/。",L"DS5 Bridge Config",MB_ICONINFORMATION);
}
void stop_offline_config() {
    if(server) {
        server->stop();
        if(listener.joinable()) listener.join();
        server.reset();
    }
}
