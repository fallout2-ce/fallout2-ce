#include "save_validator.h"

#ifdef FALLOUT_VALIDATE_SAVES

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "color.h"
#include "dbox.h"
#include "debug.h"

namespace fallout {

namespace {

    // LargeDialog fits 6 lines total (1 title + up to 5 body lines).
    // Issues kept in memory for the report. Totals are still counted beyond
    // this and everything is logged via debugPrint; 256 bounds memory use if
    // a badly corrupted save produces thousands of warnings.
    constexpr size_t kMaxStoredIssues = 256;
    // LargeDialog shows 6 text lines: 1 title + 5 body. We use 4 body lines so
    // long lines that word-wrap still fit; the last slot becomes "... and N more".
    constexpr size_t kMaxDialogBodyLines = 4;
    // Longer lines are truncated with "..." so each item fits roughly one or
    // two lines of the dialog font instead of wrapping off the box.
    constexpr size_t kMaxDialogLineChars = 48;

    bool gValidatorActive = false;
    size_t gWarningCount = 0;
    size_t gErrorCount = 0;
    std::vector<SaveValidationIssue> gIssues;

    void recordIssue(SaveValidationSeverity severity, const char* section, const char* fmt, va_list args)
    {
        char buffer[512];
        vsnprintf(buffer, sizeof(buffer), fmt, args);

        const char* safeSection = (section != nullptr && section[0] != '\0') ? section : "save";
        const char* severityLabel = (severity == SaveValidationSeverity::Error) ? "ERROR" : "WARN";
        debugPrint("\nSAVE_VALIDATOR [%s] %s: %s\n", severityLabel, safeSection, buffer);

        if (!gValidatorActive) {
            return;
        }

        if (severity == SaveValidationSeverity::Error) {
            gErrorCount++;
        } else {
            gWarningCount++;
        }

        if (gIssues.size() < kMaxStoredIssues) {
            gIssues.push_back(SaveValidationIssue { severity, safeSection, buffer });
        }
    }

    std::string formatIssueLine(const SaveValidationIssue& issue)
    {
        std::string line = "[" + issue.section + "] " + issue.message;
        if (line.size() > kMaxDialogLineChars) {
            line.resize(kMaxDialogLineChars - 3);
            line += "...";
        }
        return line;
    }

} // namespace

void saveValidatorBegin()
{
    gIssues.clear();
    gWarningCount = 0;
    gErrorCount = 0;
    gValidatorActive = true;
}

void saveValidatorEnd()
{
    gValidatorActive = false;
}

bool saveValidatorIsActive()
{
    return gValidatorActive;
}

void saveValidatorWarn(const char* section, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    recordIssue(SaveValidationSeverity::Warning, section, fmt, args);
    va_end(args);
}

void saveValidatorError(const char* section, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    recordIssue(SaveValidationSeverity::Error, section, fmt, args);
    va_end(args);
}

bool saveValidatorHasWarnings()
{
    return gWarningCount > 0;
}

bool saveValidatorHasErrors()
{
    return gErrorCount > 0;
}

size_t saveValidatorWarningCount()
{
    return gWarningCount;
}

size_t saveValidatorErrorCount()
{
    return gErrorCount;
}

const std::vector<SaveValidationIssue>& saveValidatorGetIssues()
{
    return gIssues;
}

SaveValidationReport saveValidatorBuildReport()
{
    SaveValidationReport report;

    const bool hasErrors = (gErrorCount > 0);
    const size_t totalCount = gErrorCount + gWarningCount;
    if (totalCount == 0) {
        return report;
    }

    char titleBuf[128];
    if (hasErrors) {
        snprintf(titleBuf, sizeof(titleBuf), "Save error (%zu) - load aborted", gErrorCount);
    } else {
        snprintf(titleBuf, sizeof(titleBuf), "Save repaired (%zu warning%s)", gWarningCount, gWarningCount == 1 ? "" : "s");
    }
    report.title = titleBuf;

    // Collect issues prioritizing fatal errors when load was aborted.
    std::vector<const SaveValidationIssue*> ordered;
    ordered.reserve(gIssues.size());
    for (const SaveValidationIssue& issue : gIssues) {
        if (hasErrors && issue.severity == SaveValidationSeverity::Error) {
            ordered.push_back(&issue);
        }
    }
    for (const SaveValidationIssue& issue : gIssues) {
        if (!hasErrors || issue.severity == SaveValidationSeverity::Warning) {
            ordered.push_back(&issue);
        }
    }

    const size_t maxShown = (totalCount > kMaxDialogBodyLines) ? (kMaxDialogBodyLines - 1) : totalCount;
    const size_t shown = std::min(ordered.size(), maxShown);
    for (size_t i = 0; i < shown; i++) {
        report.lines.push_back(formatIssueLine(*ordered[i]));
    }

    if (totalCount > shown) {
        char moreBuf[64];
        snprintf(moreBuf, sizeof(moreBuf), "... and %zu more (see debug.log)", totalCount - shown);
        report.lines.push_back(moreBuf);
    }

    return report;
}

void saveValidatorShowReport()
{
    SaveValidationReport report = saveValidatorBuildReport();
    if (report.title.empty()) {
        return;
    }

    std::vector<const char*> bodyPtrs;
    bodyPtrs.reserve(report.lines.size());
    for (const std::string& line : report.lines) {
        bodyPtrs.push_back(line.c_str());
    }

    showDialogBox(
        report.title.c_str(),
        bodyPtrs.empty() ? nullptr : bodyPtrs.data(),
        static_cast<int>(bodyPtrs.size()),
        169,
        116,
        COLOR_AMBER,
        nullptr,
        COLOR_AMBER,
        DialogBoxOptions::Large | DialogBoxOptions::NoHorizontalCentering | DialogBoxOptions::NoVerticalCentering);
}

} // namespace fallout

#endif // FALLOUT_VALIDATE_SAVES
