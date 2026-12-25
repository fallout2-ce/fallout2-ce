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
#include "display_monitor.h"

namespace fallout {

namespace {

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

SaveValidator gSaveValidator;

void SaveValidator::recordIssue(SaveValidationSeverity severity, const char* section, const char* fmt, va_list args)
{
    char buffer[512];
    vsnprintf(buffer, sizeof(buffer), fmt, args);

    const char* safeSection = (section != nullptr && section[0] != '\0') ? section : "save";
    const char* severityLabel = (severity == SaveValidationSeverity::Error) ? "ERROR" : "WARN";
    debugPrint("\nSAVE_VALIDATOR [%s] %s: %s\n", severityLabel, safeSection, buffer);

    if (!_active) {
        return;
    }

    if (severity == SaveValidationSeverity::Error) {
        _errorCount++;
    } else {
        _warningCount++;
    }

    // Keep up to kMaxStoredIssues entries overall, but still record fatal
    // errors even after 256 warnings so the load-failure dialog never loses
    // the actual error; _errorCount <= kMaxStoredIssues caps error memory too
    // (_errorCount was already incremented above).
    if (_issues.size() < kMaxStoredIssues || (severity == SaveValidationSeverity::Error && _errorCount <= kMaxStoredIssues)) {
        _issues.push_back(SaveValidationIssue { severity, safeSection, buffer });
    }
}

void SaveValidator::begin()
{
    _issues.clear();
    _warningCount = 0;
    _errorCount = 0;
    _active = true;
}

void SaveValidator::end()
{
    _active = false;
}

bool SaveValidator::isActive() const
{
    return _active;
}

void SaveValidator::warn(const char* section, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    recordIssue(SaveValidationSeverity::Warning, section, fmt, args);
    va_end(args);
}

void SaveValidator::error(const char* section, const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    recordIssue(SaveValidationSeverity::Error, section, fmt, args);
    va_end(args);
}

bool SaveValidator::hasWarnings() const
{
    return _warningCount > 0;
}

bool SaveValidator::hasErrors() const
{
    return _errorCount > 0;
}

size_t SaveValidator::warningCount() const
{
    return _warningCount;
}

size_t SaveValidator::errorCount() const
{
    return _errorCount;
}

const std::vector<SaveValidationIssue>& SaveValidator::issues() const
{
    return _issues;
}

SaveValidationReport SaveValidator::buildReport() const
{
    SaveValidationReport report;

    const bool hasErrors = (_errorCount > 0);
    const size_t totalCount = _errorCount + _warningCount;
    if (totalCount == 0) {
        return report;
    }

    char titleBuf[128];
    if (hasErrors) {
        snprintf(titleBuf, sizeof(titleBuf), "Save error (%zu) - load aborted", _errorCount);
    } else {
        snprintf(titleBuf, sizeof(titleBuf), "Save repaired (%zu warning%s)", _warningCount, _warningCount == 1 ? "" : "s");
    }
    report.title = titleBuf;

    // Collect issues prioritizing fatal errors when load was aborted.
    std::vector<const SaveValidationIssue*> ordered;
    ordered.reserve(_issues.size());
    for (const SaveValidationIssue& issue : _issues) {
        if (hasErrors && issue.severity == SaveValidationSeverity::Error) {
            ordered.push_back(&issue);
        }
    }
    for (const SaveValidationIssue& issue : _issues) {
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

void SaveValidator::showReport() const
{
    SaveValidationReport report = buildReport();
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

void SaveValidator::printWarningsToMonitor() const
{
    if (_warningCount == 0) {
        return;
    }

    char line[512];
    snprintf(line, sizeof(line), "Save validator: %zu warning%s repaired:", _warningCount, _warningCount == 1 ? "" : "s");
    displayMonitorAddMessage(line);

    size_t printed = 0;
    for (const SaveValidationIssue& issue : _issues) {
        if (issue.severity != SaveValidationSeverity::Warning) {
            continue;
        }

        // The monitor word-wraps long lines itself, so print the full text.
        snprintf(line, sizeof(line), "[%s] %s", issue.section.c_str(), issue.message.c_str());
        displayMonitorAddMessage(line);
        printed++;
    }

    if (_warningCount > printed) {
        snprintf(line, sizeof(line), "... and %zu more (see debug.log)", _warningCount - printed);
        displayMonitorAddMessage(line);
    }
}

} // namespace fallout

#endif // FALLOUT_VALIDATE_SAVES
