#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <utility>

// A plain-text record of what happened while the rig was running, for working out afterwards what went
// wrong at a gig: the audio device going away and coming back, late audio blocks and driver dropouts,
// warnings, and every song, scene and scene preset change. One file per day in Documents\RigBench\logs,
// named rigbench-YYYYMMDD.log; files older than `keepDays` are deleted at startup.
//
// add() may be called from any thread except the audio thread: it takes a short lock and does no file
// I/O. flush() writes what has been added, and is called a few times a second by the UI timer (and when
// the log is destroyed), so a crash loses at most the last fraction of a second.
class EventLog
{
public:
    explicit EventLog (juce::File folder, int keepDays = 30) : dir (std::move (folder))
    {
        dir.createDirectory();

        const auto cutoff = juce::Time::getCurrentTime() - juce::RelativeTime::days ((double) keepDays);
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "rigbench-*.log"))
            if (f.getLastModificationTime() < cutoff)
                f.deleteFile();
    }

    ~EventLog() { flush(); }

    void add (const juce::String& line)
    {
        const auto now = juce::Time::getCurrentTime();
        const juce::String stamp = now.formatted ("%Y-%m-%d %H:%M:%S") + "."
                                   + juce::String (now.getMilliseconds()).paddedLeft ('0', 3);

        const juce::ScopedLock sl (lock);
        pending.add (stamp + "  " + line);
    }

    // Writes the lines added since the last call (message thread).
    void flush()
    {
        juce::StringArray lines;
        {
            const juce::ScopedLock sl (lock);
            lines.swapWith (pending);
        }

        if (lines.isEmpty())
            return;

        currentFile().appendText (lines.joinIntoString ("\n") + "\n");
    }

    juce::File currentFile() const
    {
        return dir.getChildFile ("rigbench-" + juce::Time::getCurrentTime().formatted ("%Y%m%d") + ".log");
    }

    const juce::File& folder() const noexcept { return dir; }

    // ---- Crash record (README section 44) ------------------------------------------------------------------
    // Whether the last session in these lines ended with "RigBench closed". A session starts with a line ending
    // "RigBench <version> started". Lines with no session in them count as clean (nothing to report).
    static bool sessionEndedCleanly (const juce::StringArray& lines)
    {
        int lastStart = -1;
        for (int i = lines.size(); --i >= 0;)
            if (isStartLine (lines[i])) { lastStart = i; break; }

        if (lastStart < 0)
            return true;

        for (int i = lastStart + 1; i < lines.size(); ++i)
            if (lines[i].trimEnd().endsWith ("  RigBench closed"))
                return true;

        return false;
    }

    // The same test on the two newest log files in a folder (older first), so a session that ran past midnight
    // is still seen whole. Call before the new session writes its own "started" line.
    static bool previousSessionEndedCleanly (const juce::File& logFolder)
    {
        auto files = logFolder.findChildFiles (juce::File::findFiles, false, "rigbench-*.log");
        std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName() < b.getFileName(); });

        juce::StringArray lines;
        for (int i = juce::jmax (0, files.size() - 2); i < files.size(); ++i)
            lines.addLines (files[i].loadFileAsString());

        return sessionEndedCleanly (lines);
    }

    bool previousSessionEndedCleanly() const { return previousSessionEndedCleanly (dir); }

    // A best-effort record of a crash: JUCE calls the handler from the crashing process (any platform). It writes
    // the lines still waiting (only if no other thread holds the lock), then "CRASH" and a stack trace. In a
    // crashed process even this can fail; then only the trace is lost, and the next start still reports that the
    // session ended without closing.
    static void installCrashHandler (EventLog* log)
    {
        crashTarget() = log;
        juce::SystemStats::setApplicationCrashHandler (log != nullptr ? &handleCrash : nullptr);
    }

private:
    static bool isStartLine (const juce::String& line)
    {
        const auto t = line.trimEnd();
        return t.contains ("  RigBench ") && t.endsWith (" started");
    }

    static EventLog*& crashTarget() { static EventLog* target = nullptr; return target; }

    static void handleCrash (void*)
    {
        if (auto* log = crashTarget())
        {
            juce::StringArray lines;
            {
                const juce::ScopedTryLock sl (log->lock);
                if (sl.isLocked())
                    lines.swapWith (log->pending);
            }
            lines.add (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S") + "  CRASH: RigBench stopped unexpectedly");
            lines.add (juce::SystemStats::getStackBacktrace());
            log->currentFile().appendText (lines.joinIntoString ("\n") + "\n");
        }
    }

    juce::File dir;
    juce::CriticalSection lock;
    juce::StringArray pending;

    JUCE_DECLARE_NON_COPYABLE (EventLog)
};
