#include "controllers/AuthController.hpp"
#include <drogon/HttpAppFramework.h>
#include "common/Config.hpp"
#include "auth/JwtUtil.hpp"
#include "controllers/ForumController.hpp"
#include "controllers/ThreadController.hpp"
#include "controllers/UserController.hpp"
#include "controllers/LinkPreviewController.hpp"
#include "controllers/ChatController.hpp"
#include "controllers/WsController.hpp"
#include "db/DatabaseFactory.hpp"
#include "filters/AuthFilter.hpp"
#include <memory>
#include <drogon/drogon.h>
#include <string>

int main() {

    drogon::app().loadConfigFile("config/config.json");
    AppConfig appConfig = loadConfig();
    std::string url = appConfig.minio.baseUrl;
    JwtUtil::init(appConfig.jwt.secret, appConfig.jwt.issuer);

    [[maybe_unused]] auto db = createDatabase(appConfig.db);

    drogon::app().registerFilter(  std::make_shared<AuthFilter>());
    drogon::app().registerController(std::make_shared<AuthController>(*db));
    drogon::app().registerController(std::make_shared<ForumController>(*db));
    drogon::app().registerController(std::make_shared<ThreadController>(*db,url));
    drogon::app().registerController(std::make_shared<UserController>(*db));
    drogon::app().registerController(std::make_shared<LinkPreviewController>());
    drogon::app().registerController(std::make_shared<ChatController>(*db));
    drogon::app().registerController(std::make_shared<WsController>(*db));
    drogon::app().run();


    return 0;
}