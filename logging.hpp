#pragma once
#include <fstream>
#include <memory>
#include <string>

struct LogEvent {
    std::string timestamp, level, source, message;
    static std::string currentTimestamp();
    static LogEvent create(const std::string& level, const std::string& source, const std::string& message);
};

// форматтер превращает событие в строку выбранного формата
class ILogFormatter {
public:
    virtual ~ILogFormatter() = default;
    virtual std::string format(const LogEvent& event) const = 0;
};
class TextFormatter final : public ILogFormatter {
public:
    std::string format(const LogEvent& event) const override;
};
class JsonFormatter final : public ILogFormatter {
public:
    std::string format(const LogEvent& event) const override;
};
class CsvFormatter final : public ILogFormatter {
public:
    std::string format(const LogEvent& event) const override;
};
std::unique_ptr<ILogFormatter> createFormatter(const std::string& type);

// LoggingProxy форматирует событие один раз и передаёт готовую строку приёмнику.
// логгер принимает готовую запись для вывода
class ILogger {
public:
    virtual ~ILogger() = default;
    virtual void log(const LogEvent& event) = 0;
    virtual void write(const std::string& formattedMessage) = 0;
};

// Ошибка записи журнала не должна нарушать уже выполненную бизнес-операцию.
void logSafely(const std::shared_ptr<ILogger>& logger, const LogEvent& event) noexcept;
class ConsoleLogger final : public ILogger {
public:
    void log(const LogEvent& event) override;
    void write(const std::string& formattedMessage) override;
};
class FileLogger final : public ILogger {
    std::ofstream file_;
    std::string fileName_;

public:
    explicit FileLogger(const std::string& fileName);
    ~FileLogger() override = default;
    FileLogger(const FileLogger&) = delete;
    FileLogger& operator=(const FileLogger&) = delete;
    FileLogger(FileLogger&&) = delete;
    FileLogger& operator=(FileLogger&&) = delete;
    void log(const LogEvent& event) override;
    void write(const std::string& formattedMessage) override;
    const std::string& fileName() const;
};
class NullLogger final : public ILogger {
public:
    void log(const LogEvent& event) override;
    void write(const std::string& formattedMessage) override;
};
// прокси выбирает формат записи и адресата журнала
class LoggingProxy final : public ILogger {
    std::unique_ptr<ILogger> currentLogger_;
    std::unique_ptr<ILogFormatter> formatter_;

public:
    LoggingProxy();
    LoggingProxy(std::unique_ptr<ILogger> logger, std::unique_ptr<ILogFormatter> formatter);
    LoggingProxy(const LoggingProxy&) = delete;
    LoggingProxy& operator=(const LoggingProxy&) = delete;
    void log(const LogEvent& event) override;
    void write(const std::string& formattedMessage) override;
    void setLogger(std::unique_ptr<ILogger> logger);
    void setFormatter(std::unique_ptr<ILogFormatter> formatter);
    void setLoggerFromString(const std::string& type, const std::string& fileName = "shop.log");
    void setFormatterFromString(const std::string& type);
};
