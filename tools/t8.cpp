// The crash record (README section 44): a session whose log has no "RigBench closed" line ended without closing
// (a crash, a hang that was killed, or a power cut), and the next start must say so.
#include "Core/EventLog.h"

#include <cstdio>

static juce::StringArray L (std::initializer_list<const char*> lines)
{
    juce::StringArray a;
    for (auto* l : lines) a.add (l);
    return a;
}

int main()
{
    const auto clean = L ({ "2026-11-30 20:00:00.000  RigBench 0.1.0 started", "2026-11-30 20:00:01.000  Song 1 of 24: X",
                            "2026-11-30 22:00:00.000  RigBench closed" });
    const auto crashed = L ({ "2026-11-30 20:00:00.000  RigBench 0.1.0 started", "2026-11-30 20:00:01.000  Song 1 of 24: X" });
    const auto cleanThenCrash = L ({ "2026-11-30 18:00:00.000  RigBench 0.1.0 started", "2026-11-30 18:10:00.000  RigBench closed",
                                     "2026-11-30 20:00:00.000  RigBench 0.1.0 started", "2026-11-30 20:30:00.000  Tuner on (outputs muted)" });
    const auto crashThenClean = L ({ "2026-11-30 18:00:00.000  RigBench 0.1.0 started",
                                     "2026-11-30 20:00:00.000  RigBench 0.1.0 started", "2026-11-30 21:00:00.000  RigBench closed" });

    std::printf ("scan: clean %d crashed %d empty %d clean-then-crash %d crash-then-clean %d\n",
                 (int) EventLog::sessionEndedCleanly (clean), (int) EventLog::sessionEndedCleanly (crashed),
                 (int) EventLog::sessionEndedCleanly ({}), (int) EventLog::sessionEndedCleanly (cleanThenCrash),
                 (int) EventLog::sessionEndedCleanly (crashThenClean));

    // Files: a session that started before midnight and crashed after it spans two daily files.
    auto dir = juce::File::createTempFile ("t8logs");
    dir.createDirectory();
    const bool noLogs = EventLog::previousSessionEndedCleanly (dir);

    dir.getChildFile ("rigbench-20200101.log").replaceWithText ("2026-11-29 23:50:00.000  RigBench 0.1.0 started\n");
    dir.getChildFile ("rigbench-20200102.log").replaceWithText ("2026-11-30 00:10:00.000  Song 3 of 24: Y\n");
    const bool overMidnightCrash = EventLog::previousSessionEndedCleanly (dir);

    dir.getChildFile ("rigbench-20200102.log").appendText ("2026-11-30 01:00:00.000  RigBench closed\n");
    const bool overMidnightClean = EventLog::previousSessionEndedCleanly (dir);

    // A new session through the real EventLog: started, flushed, not closed.
    {
        EventLog log (dir);
        log.add ("RigBench 0.1.0 started");
        log.flush();
    }
    const bool afterUnclosed = EventLog::previousSessionEndedCleanly (dir);
    {
        EventLog log (dir);
        log.add ("RigBench 0.1.0 started");
        log.add ("RigBench closed");
    }   // flushed by the destructor
    const bool afterClosed = EventLog::previousSessionEndedCleanly (dir);

    std::printf ("files: none %d midnight-crash %d midnight-clean %d unclosed %d closed %d\n",
                 (int) noLogs, (int) overMidnightCrash, (int) overMidnightClean, (int) afterUnclosed, (int) afterClosed);
    dir.deleteRecursively();
}
