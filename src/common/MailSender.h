#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace campuswall {

struct MailConfig {
    std::string secretId;
    std::string secretKey;
    std::string region = "ap-hongkong";
    std::string fromEmail;
    std::string replyTo;
    uint64_t defaultTemplateId = 0;
};

struct MailResult {
    bool success = false;
    std::string messageId;
    std::string errorCode;
    std::string errorMessage;
    std::string requestId;
};

/**
 * Tencent Cloud SES template mail sender (process-wide singleton).
 *
 * - init() is thread-safe and rebuilds the SDK client from the supplied config.
 * - sendTemplate() is blocking and never throws; failures are reported through
 *   MailResult (errorCode is "NotInitialized" when credentials are absent).
 * - sendTemplateAsync() runs the send on a detached worker thread; the optional
 *   callback is invoked from that worker thread, so it must not reference local
 *   objects that may already have been destroyed.
 */
class MailSender {
public:
    static MailSender& instance();

    void init(const MailConfig& config);
    bool initialized() const;

    MailResult sendTemplate(const std::vector<std::string>& to,
                            const std::map<std::string, std::string>& templateData,
                            const std::string& subject,
                            uint64_t templateId = 0) noexcept;

    void sendTemplateAsync(std::vector<std::string> to,
                           std::map<std::string, std::string> templateData,
                           std::string subject,
                           std::function<void(const MailResult&)> callback = nullptr,
                           uint64_t templateId = 0) noexcept;

private:
    MailSender();
    ~MailSender();
    MailSender(const MailSender&) = delete;
    MailSender& operator=(const MailSender&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
    mutable std::mutex mutex_;
};

}  // namespace campuswall
