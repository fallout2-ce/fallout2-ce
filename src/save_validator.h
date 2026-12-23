#ifndef SAVE_VALIDATOR_H
#define SAVE_VALIDATOR_H

#ifdef FALLOUT_VALIDATE_SAVES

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

void saveValidatorBegin();
void saveValidatorEnd();
bool saveValidatorIsActive();

void saveValidatorWarn(const char* section, const char* fmt, ...);
void saveValidatorError(const char* section, const char* fmt, ...);

bool saveValidatorHasWarnings();
bool saveValidatorHasErrors();
size_t saveValidatorWarningCount();
size_t saveValidatorErrorCount();
const std::vector<SaveValidationIssue>& saveValidatorGetIssues();

// Formats a concise summary suitable for the in-game Large dialog box.
SaveValidationReport saveValidatorBuildReport();

// Displays an in-game dialog box summarizing fatal errors (if any) or
// repaired warnings (if any).
void saveValidatorShowReport();

} // namespace fallout

#endif // FALLOUT_VALIDATE_SAVES

#endif // SAVE_VALIDATOR_H
