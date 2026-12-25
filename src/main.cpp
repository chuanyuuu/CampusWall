#include "controllers/AuthController.hpp"
#include <drogon/HttpAppFramework.h>
#include "common/Config.hpp"
#include "common/MailSender.h"
#include "auth/JwtUtil.hpp"
#include "controllers/ForumController.hpp"
#include "controllers/ThreadController.hpp"
#include "controllers/UserController.hpp"
#include "controllers/AttachmentController.hpp"
#include "common/MinioClient.h"
#include "controllers/LinkPreviewController.hpp"
#include "controllers/ChatController.hpp"
#include "controllers/WsController.hpp"
#include "db/DatabaseFactory.hpp"
#include "filters/AuthFilter.hpp"
#include <exception>
#include <iostream>
#include <memory>
#include <drogon/drogon.h>
#include <string>

int main() {

    drogon::app().loadConfigFile("config/config.json");
    AppConfig appConfig = loadConfig();
    std::string url = appConfig.minio.baseUrl;
    JwtUtil::init(appConfig.jwt.secret, appConfig.jwt.issuer);

    auto& mailer = campuswall::MailSender::instance();
    if (!appConfig.mail.secretId.empty() && !appConfig.mail.secretKey.empty()) {
        try {
            mailer.init(appConfig.mail);
            if (appConfig.mail.fromEmail.empty() || appConfig.mail.defaultTemplateId == 0) {
                std::cerr << "[WARN] MailSender initialized, but fromEmail/defaultTemplateId is incomplete; pass templateId explicitly or fill config\n";
            } else {
                std::cerr << "[INFO] MailSender initialized: region=" << appConfig.mail.region << '\n';
            }
        } catch (const std::exception& e) {
            std::cerr << "[ERROR] MailSender init failed: " << e.what() << '\n';
        }
    } else {
        std::cerr << "[WARN] MailSender disabled: custom_config.tencentsdk.secretId/secretKey is empty\n";
    }

    [[maybe_unused]] auto db = createDatabase(appConfig.db);

    {
        campuswall::MinioClient storage(appConfig.minio);
        std::string storageError;
        if (storage.ensureBucket(storageError)) {
            std::cerr << "[INFO] MinIO storage ready: bucket=" << appConfig.minio.bucket << '\n';
        } else {
            std::cerr << "[WARN] MinIO storage not ready: " << storageError << '\n';
        }
    }

    drogon::app().registerFilter(  std::make_shared<AuthFilter>());
    drogon::app().registerController(std::make_shared<AuthController>(*db, appConfig.auth.requireEmailCode));
    drogon::app().registerController(std::make_shared<ForumController>(*db));
    drogon::app().registerController(std::make_shared<ThreadController>(*db,url));
    drogon::app().registerController(std::make_shared<AttachmentController>(*db, appConfig.minio));
    drogon::app().registerController(std::make_shared<UserController>(*db, appConfig.minio));
    drogon::app().registerController(std::make_shared<LinkPreviewController>());
    drogon::app().registerController(std::make_shared<ChatController>(*db));
    drogon::app().registerController(std::make_shared<WsController>(*db));
    drogon::app().run();


    return 0;
}