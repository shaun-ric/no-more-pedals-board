// Safe saving (README section 45). juce::File::replaceWithText ignores a failed write: on a full disk it replaced a
// good file with a truncated one and still returned true. Library::safeWrite must return false and leave the old
// file alone; readers fall back to "<name>.bak" when the main file is damaged.
// A full disk is simulated with a 4 KB file-size limit (setrlimit), which works the same way for this purpose.
#include "Core/Library.h"

#include <csignal>
#include <cstdio>
#include <sys/resource.h>

int main()
{
    std::signal (SIGXFSZ, SIG_IGN);   // otherwise writing past the limit ends the process

    auto dir = juce::File::createTempFile ("t11");
    dir.createDirectory();
    const auto file = dir.getChildFile ("settings.json");

    juce::String good = "{\"version\": 1, \"entry\": 3, \"pad\": \"";
    good << juce::String::repeatedString ("x", 1500) << "\"}";
    const bool first = Library::safeWrite (file, good, true);

    juce::String big = "{\"version\": 1, \"pad\": \"";
    big << juce::String::repeatedString ("y", 10000) << "\"}";

    rlimit old {};
    getrlimit (RLIMIT_FSIZE, &old);
    rlimit lim = old;
    lim.rlim_cur = 4096;
    setrlimit (RLIMIT_FSIZE, &lim);
    const bool full = Library::safeWrite (file, big, true);
    setrlimit (RLIMIT_FSIZE, &old);

    const bool intact = file.loadFileAsString() == good;
    const bool noTemp = ! dir.getChildFile ("settings.json.saving").exists();
    std::printf ("full disk: first %d returned %d original-intact %d temp-gone %d\n", (int) first, (int) full, (int) intact, (int) noTemp);

    // A good save keeps the previous file as .bak.
    juce::String second = "{\"version\": 1, \"entry\": 4}";
    const bool ok2 = Library::safeWrite (file, second, true);
    const bool bakIsOld = Library::backupOf (file).loadFileAsString() == good;
    std::printf ("backup: saved %d bak-is-previous %d\n", (int) ok2, (int) bakIsOld);

    // A damaged main file (a power cut leaving it truncated): the reader takes the backup.
    file.replaceWithText ("{\"version\": 1, \"ent");
    bool usedBackup = false;
    const juce::var v = Library::readJsonWithBackup (file, usedBackup);
    std::printf ("damaged: used-backup %d entry %d\n", (int) usedBackup, (int) v.getProperty ("entry", juce::var (-1)));

    // A damaged file is never copied over the good backup by the next save.
    Library::safeWrite (file, second, true);
    const bool bakStillGood = Library::backupOf (file).loadFileAsString() == good;
    bool used2 = true;
    const juce::var v2 = Library::readJsonWithBackup (file, used2);
    std::printf ("after repair: bak-kept %d used-backup %d entry %d\n", (int) bakStillGood, (int) used2, (int) v2.getProperty ("entry", juce::var (-1)));

    dir.deleteRecursively();
}
