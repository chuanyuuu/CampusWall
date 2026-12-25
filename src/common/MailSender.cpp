#include "common/MailSender.h"
#include "common/Logger.hpp"

#include <tencentcloud/core/Credential.h>
#include <tencentcloud/ses/v20201002/SesClient.h>
#include <tencentcloud/ses/v20201002/model/SendEmailRequest.h>
#include <tencentcloud/ses/v20201002/model/SendEmailResponse.h>
#include <tencentcloud/ses/v20201002/model/Template.h>

#include <json/json.h>

#include <exception>
#include <thread>
#include <utility>

namespace campuswall {

using namespace TencentCloud;
using namespace TencentCloud::Ses::V20201002;
using namespace TencentCloud::Ses::V20201002::Model;

namespace {

std::string trimCopy(const std::string& text) {
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}


std::string serializeTemplateData(const std::map<std::string, std::string>& data) {
    Json::Value object(Json::objectValue);
    for (const auto& item : data) {
        object[item.first] = item.second;
    }
    Json::StreamWriterBuilder builder;
    builder["indentation"] = "";
    builder["emitUTF8"] = true;
    return Json::writeString(builder, object);
}

MailResult makeError(std::string code, std::string message, std::string requestId = {}) {
    MailResult result;
    result.success = false;
    result.errorCode = std::move(code);
    result.errorMessage = std::move(message);
    result.requestId = std::move(requestId);
    return result;
}

} 

struct MailSender::Impl {
    MailConfig config;
    std::shared_ptr<Credential> cred;
    std::shared_ptr<SesClient> client;
};

MailSender::MailSender() : impl_(std::make_unique<Impl>()) {}
MailSender::~MailSender() = default;

MailSender& MailSender::instance() {
    static MailSender inst;
    return inst;
}

void MailSender::init(const MailConfig& config) {
    MailConfig normalized = config;
    if (normalized.region.empty()) normalized.region = "ap-hongkong";

    std::shared_ptr<Credential> cred;
    std::shared_ptr<SesClient> client;
    if (!normalized.secretId.empty() && !normalized.secretKey.empty()) {
        cred = std::make_shared<Credential>(normalized.secretId, normalized.secretKey);
        client = std::make_shared<SesClient>(*cred, normalized.region);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    impl_->config = std::move(normalized);
    impl_->cred = std::move(cred);
    impl_->client = std::move(client);
}

bool MailSender::initialized() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return impl_->client != nullptr;
}

MailResult MailSender::sendTemplate(
    const std::vector<std::string>& to,
    const std::map<std::string, std::string>& templateData,
    const std::string& subject,
    uint64_t templateId) noexcept {

    try {
        std::shared_ptr<SesClient> clientPtr;
        MailConfig cfg;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            clientPtr = impl_->client;
            cfg = impl_->config;
        }

        if (!clientPtr) {
            return makeError("NotInitialized", "MailSender is not initialized");
        }

        const std::string from = trimCopy(cfg.fromEmail);
        if (from.empty()) {
            return makeError("InvalidArgument", "MailSender fromEmail is not configured");
        }

        const uint64_t effectiveTemplateId =
            templateId != 0 ? templateId : cfg.defaultTemplateId;
        if (effectiveTemplateId == 0) {
            return makeError("InvalidArgument", "Mail template id is not configured");
        }

        if (subject.find_first_not_of(" \t\r\n") == std::string::npos) {
            return makeError("InvalidArgument", "Email subject is empty");
        }

        std::vector<std::string> recipients;
        recipients.reserve(to.size());
        for (const auto& raw : to) {
            std::string address = trimCopy(raw);
            if (!address.empty()) recipients.push_back(std::move(address));
        }
        if (recipients.empty()) {
            return makeError("InvalidArgument", "Recipient list is empty");
        }
        if (recipients.size() > 50) {
            return makeError("InvalidArgument", "Too many recipients (max 50)");
        }

        std::string templateDataJson;
        try {
            templateDataJson = serializeTemplateData(templateData);
        } catch (const std::exception& e) {
            return makeError("SerializationError", e.what());
        }

        SendEmailRequest req;
        req.SetFromEmailAddress(from);
        req.SetSubject(subject);
        req.SetDestination(recipients);
        const std::string replyTo = trimCopy(cfg.replyTo);
        req.SetReplyToAddresses(replyTo.empty() ? from : replyTo);

        Template tpl;
        tpl.SetTemplateID(effectiveTemplateId);
        tpl.SetTemplateData(templateDataJson);
        req.SetTemplate(tpl);

        auto outcome = clientPtr->SendEmail(req);
        if (outcome.IsSuccess()) {
            MailResult result;
            result.success = true;
            result.messageId = outcome.GetResult().GetMessageId();
            LOG_INFO << "MailSender: template email accepted, recipients="
                     << recipients.size() << ", templateId=" << effectiveTemplateId
                     << ", messageId=" << result.messageId;
            return result;
        }

        auto error = outcome.GetError();
        MailResult result = makeError(error.GetErrorCode(), error.GetErrorMessage(), error.GetRequestId());
        LOG_ERROR << "MailSender: send failed, code=" << result.errorCode
                  << ", message=" << result.errorMessage
                  << ", requestId=" << result.requestId;
        return result;
    } catch (const std::exception& e) {
        LOG_ERROR << "MailSender: send exception: " << e.what();
        return makeError("Exception", e.what());
    } catch (...) {
        LOG_ERROR << "MailSender: send exception: unknown error";
        return makeError("UnknownException", "Unknown error while sending email");
    }
}

void MailSender::sendTemplateAsync(
    std::vector<std::string> to,
    std::map<std::string, std::string> templateData,
    std::string subject,
    std::function<void(const MailResult&)> callback,
    uint64_t templateId) noexcept {

    auto task = [this, to = std::move(to), templateData = std::move(templateData),
                 subject = std::move(subject), callback = callback, templateId]() {
        MailResult result = sendTemplate(to, templateData, subject, templateId);
        if (!callback) return;
        try {
            callback(result);
        } catch (const std::exception& e) {
            LOG_ERROR << "MailSender: async callback exception: " << e.what();
        } catch (...) {
            LOG_ERROR << "MailSender: async callback exception: unknown error";
        }
    };

    try {
        std::thread(std::move(task)).detach();
    } catch (const std::exception& e) {
        LOG_ERROR << "MailSender: failed to start async worker: " << e.what();
        if (callback) {
            try {
                callback(makeError("ThreadStartFailed", e.what()));
            } catch (...) {
                LOG_ERROR << "MailSender: async callback exception after thread start failure";
            }
        }
    } catch (...) {
        LOG_ERROR << "MailSender: failed to start async worker: unknown error";
        if (callback) {
            try {
                callback(makeError("ThreadStartFailed", "Failed to start async mail worker"));
            } catch (...) {
                LOG_ERROR << "MailSender: async callback exception after thread start failure";
            }
        }
    }
}

}
