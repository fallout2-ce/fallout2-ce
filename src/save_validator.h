#ifndef SAVE_VALIDATOR_H
#define SAVE_VALIDATOR_H

#ifdef FALLOUT_VALIDATE_SAVES

#include <cstdarg>
#include <cstddef>
#include <string>
#include <vector>

namespace fallout {

enum class SaveValidationSeverity {
    Warning,
    Error,
};

struct SaveValidationIssue {
    SaveValidationSeverity severity;
    std::string section;
    std::string message;
};

struct SaveValidationReport {
    std::string title;
    std::vector<std::string> lines;
};

// Collects problems found while loading a save game. Repairable problems are
// warnings (the value is fixed and loading continues), unrepairable ones are
// errors (loading is aborted). A session spans one lsgLoadGameInSlot call.
class SaveValidator {
public:
    void begin();
    void end();
    bool isActive() const;

    void warn(const char* section, const char* fmt, ...);
    void error(const char* section, const char* fmt, ...);

    bool hasWarnings() const;
    bool hasErrors() const;
    size_t warningCount() const;
    size_t errorCount() const;
    const std::vector<SaveValidationIssue>& issues() const;

    // Formats a concise summary suitable for the in-game Large dialog box.
    SaveValidationReport buildReport() const;

    // Displays an in-game dialog box summarizing fatal errors (if any) or
    // repaired warnings (if any).
    void showReport() const;

    // Prints repaired warnings into the bottom-left display monitor (one line
    // per warning). Used after a successful load, before "Game loaded.".
    void printWarningsToMonitor() const;

private:
    void recordIssue(SaveValidationSeverity severity, const char* section, const char* fmt, va_list args);

    bool _active = false;
    size_t _warningCount = 0;
    size_t _errorCount = 0;
    std::vector<SaveValidationIssue> _issues;
};

extern SaveValidator gSaveValidator;

} // namespace fallout

#endif // FALLOUT_VALIDATE_SAVES

#endif // SAVE_VALIDATOR_H
