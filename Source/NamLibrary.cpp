#include "NamLibrary.h"

#include "Tone3000.h"

#include <map>
#include <regex>
#include <vector>

namespace namlib
{
namespace
{
juce::File legacyFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("shred-meOff").getChildFile ("TONE3000");
}

juce::var readNote (const juce::File& nam)
{
    const auto note = juce::JSON::parse (tone3000::noteFor (nam));
    return note.isObject() ? note : juce::var();
}

void writeNote (const juce::File& nam, const juce::var& note)
{
    tone3000::noteFor (nam).replaceWithText (juce::JSON::toString (note));
}

juce::String folderLabel (const juce::File& nam)
{
    const auto parent = nam.getParentDirectory();
    if (parent == irRoot())
        return "My IRs";

    if (parent == root() || parent == cabinetRoot())
        return "Other";

    // Copies made on this PC from ToneGrid's own folders end in a label that says so; the amp's name is what the library shows.
    return parent.getFileName().replace (" (ToneGrid local copy)", "");
}

// What a .nam file says about itself: the start of the file holds {"version":..,"metadata":{..,"gear_type":"amp"|"pedal"|"amp_cab"|..}, ...} before the long list of weights.
juce::String gearInFile (const juce::File& nam)
{
    juce::FileInputStream in (nam);

    if (! in.openedOk())
        return {};

    juce::MemoryBlock head;
    in.readIntoMemoryBlock (head, 16384);
    const auto text = head.toString();
    const int at = text.indexOf ("\"gear_type\"");

    if (at < 0)
        return {};

    const auto after = text.substring (at + 11).fromFirstOccurrenceOf (":", false, false).trimStart();
    return after.startsWithChar ('"') ? after.substring (1).upToFirstOccurrenceOf ("\"", false, false) : juce::String();
}

// What a .nam file says about its sound: the tone type and gain setting its metadata block records (when it has them).
struct FileMeta { juce::String toneType; double gain = -1.0; };

FileMeta metaInFile (const juce::File& nam)
{
    FileMeta m;
    juce::FileInputStream in (nam);

    if (! in.openedOk())
        return m;

    juce::MemoryBlock head;
    in.readIntoMemoryBlock (head, 6144);
    const auto text = head.toString();
    const int start = text.indexOf ("\"metadata\"");

    if (start < 0)
        return m;

    int end = text.length();

    for (const char* stop : { "\"architecture\"", "\"config\"" })
        if (const int at = text.indexOf (start, stop); at > 0)
            end = juce::jmin (end, at);

    const auto block = text.substring (start, end);

    if (const int at = block.indexOf ("\"gain\""); at >= 0)
    {
        const auto after = block.substring (at + 6).fromFirstOccurrenceOf (":", false, false).trimStart();

        if (after.isNotEmpty() && (after[0] == '-' || after[0] == '.' || juce::CharacterFunctions::isDigit (after[0])))
            m.gain = after.getDoubleValue();
    }

    if (const int at = block.indexOf ("\"tone_type\""); at >= 0)
    {
        const auto after = block.substring (at + 11).fromFirstOccurrenceOf (":", false, false).trimStart();

        if (after.startsWithChar ('"'))
            m.toneType = after.substring (1).upToFirstOccurrenceOf ("\"", false, false).toLowerCase();
    }

    return m;
}

juce::StringArray catchAllFolders()
{
    return { "downloads", "documents", "desktop", "nam", "nams", "profiles", "models", "captures", "tone3000", "nam profiles", "music", "my documents", "temp", "tmp" };
}
}

juce::File root()
{
    for (const char* name : { "SHRED_NAM_LIBRARY", "SHRED_TONE3000_FOLDER" })
        if (const auto over = juce::SystemStats::getEnvironmentVariable (name, {}); over.isNotEmpty())
            return juce::File (over);

    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("shred-meOff").getChildFile ("NAM Profiles");
}

juce::File irRoot()
{
    if (const auto over = juce::SystemStats::getEnvironmentVariable ("SHRED_IR_FOLDER", {}); over.isNotEmpty())
        return juce::File (over);

    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("IRs");
}

juce::File cabinetRoot()
{
    if (const auto over = juce::SystemStats::getEnvironmentVariable ("SHRED_IR_FOLDER", {}); over.isNotEmpty())
        return juce::File (over).getChildFile ("Cabinet packs");

    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("IRs").getChildFile ("Cabinet packs");
}

bool isInLibrary (const juce::File& file)
{
    return file != juce::File {} && file.isAChildOf (root());
}

juce::var packInfoFor (const juce::File& source)
{
    // A TONE3000 pack folder (one tone, several models) carries .tonegrid-tone3000.json: title, creator, licence, type, link and the model names.
    const auto info = source.getParentDirectory().getChildFile (".tonegrid-tone3000.json");
    const auto json = info.existsAsFile() ? juce::JSON::parse (info) : juce::var();
    return json.isObject() ? json : juce::var();
}

juce::String ampNameFor (const juce::File& source)
{
    if (const auto pack = packInfoFor (source); pack.isObject() && pack["title"].toString().trim().isNotEmpty())
        return pack["title"].toString().trim();

    const auto parent = source.getParentDirectory();
    const auto name = parent.getFileName().trim();

    if (name.isEmpty() || parent == parent.getParentDirectory() || catchAllFolders().contains (name, true)
        || parent == juce::File::getSpecialLocation (juce::File::userHomeDirectory))
        return "Imported";

    return name;
}

bool importFile (const juce::File& source, juce::File& result, juce::String& problem)
{
    if (isInLibrary (source))
    {
        result = source;
        return true;
    }

    if (! source.existsAsFile())
    {
        problem = "\"" + source.getFileName() + "\" is not there.";
        return false;
    }

    {
        // Only things that look like a profile: JSON with a config or an architecture near the top (a stray file is not copied in).
        juce::MemoryBlock head;
        juce::FileInputStream in (source);

        if (in.openedOk())
            in.readIntoMemoryBlock (head, 4096);

        const auto text = head.toString();

        if (! text.trimStart().startsWithChar ('{') || ! (text.contains ("\"config\"") || text.contains ("\"architecture\"")))
        {
            problem = "\"" + source.getFileName() + "\" does not look like a Neural Amp Modeler profile.";
            return false;
        }
    }

    const auto amp = ampNameFor (source);
    const auto dir = root().getChildFile (tone3000::safeFileName (amp));
    auto dest = dir.getChildFile (source.getFileName());

    if (dest.existsAsFile() && dest.getSize() == source.getSize())
    {
        result = dest;   // the same file was added before
        return true;
    }

    if (! dir.createDirectory().wasOk())
    {
        problem = "Could not make the folder " + dir.getFullPathName() + ".";
        return false;
    }

    dest = dest.getNonexistentSibling (false);

    if (! source.copyFileTo (dest))
    {
        problem = "Could not copy \"" + source.getFileName() + "\" into the library.";
        return false;
    }

    auto* note = new juce::DynamicObject();
    note->setProperty ("title", amp);
    note->setProperty ("model", dest.getFileNameWithoutExtension());
    note->setProperty ("source", "added from this PC");

    if (const auto pack = packInfoFor (source); pack.isObject())   // a TONE3000 pack keeps its creator, licence, type and link with each model
    {
        juce::String model = source.getFileNameWithoutExtension();

        if (const auto* models = pack["models"].getArray())
            for (const auto& m : *models)
                if (m["file"].toString().equalsIgnoreCase (source.getFileName()) && m["name"].toString().isNotEmpty())
                    model = m["name"].toString();

        note->setProperty ("model", model);
        note->setProperty ("creator", pack["creator"].toString());
        note->setProperty ("creator_id", pack["creator_id"].toString());
        note->setProperty ("license", pack["license"].toString());
        note->setProperty ("gear", pack["gear"].toString());
        note->setProperty ("tone_id", pack["tone_id"]);
        note->setProperty ("source", pack["url"].toString().isNotEmpty() ? pack["url"].toString() : pack["source"].toString());
    }

    writeNote (dest, juce::var (note));
    result = dest;
    return true;
}

// A cabinet pack: a folder of IRs (.wav) with .tonegrid-cabinet.json beside them (title, creator, licence, link, the IRs' names).
static void importCabinetPack (const juce::File& dir, int& added, int& already)
{
    const auto info = juce::JSON::parse (dir.getChildFile (".tonegrid-cabinet.json"));

    if (! info.isObject())
        return;

    const auto title = info["title"].toString().trim().isNotEmpty() ? info["title"].toString().trim() : dir.getFileName();
    const auto dest = cabinetRoot().getChildFile (tone3000::safeFileName (title));

    for (const auto& wav : dir.findChildFiles (juce::File::findFiles, false, "*.wav"))
    {
        const auto target = dest.getChildFile (wav.getFileName());

        if (target.existsAsFile() && target.getSize() == wav.getSize())
        {
            ++already;
            continue;
        }

        if (! dest.createDirectory().wasOk() || ! wav.copyFileTo (target))
            continue;

        juce::String model = wav.getFileNameWithoutExtension();

        if (const auto* models = info["models"].getArray())
            for (const auto& m : *models)
                if (m["file"].toString().equalsIgnoreCase (wav.getFileName()) && m["name"].toString().isNotEmpty())
                    model = m["name"].toString();

        auto* note = new juce::DynamicObject();
        note->setProperty ("title", title);
        note->setProperty ("model", model);
        note->setProperty ("creator", info["creator"].toString());
        note->setProperty ("license", info["license"].toString());
        note->setProperty ("gear", "cab");
        note->setProperty ("tone_id", info["tone_id"]);
        note->setProperty ("source", info["source"].toString());
        writeNote (target, juce::var (note));
        ++added;
    }
}

int importFolder (const juce::File& folder, int& already)
{
    int added = 0;
    already = 0;

    for (const auto& marker : folder.findChildFiles (juce::File::findFiles, true, ".tonegrid-cabinet.json"))
        importCabinetPack (marker.getParentDirectory(), added, already);

    for (const auto& f : folder.findChildFiles (juce::File::findFiles, true, "*.nam"))
    {
        const auto before = ! isInLibrary (f) && root().getChildFile (tone3000::safeFileName (ampNameFor (f))).getChildFile (f.getFileName()).existsAsFile();
        juce::File out;
        juce::String problem;

        if (importFile (f, out, problem))
            (before ? already : added) += 1;
    }

    return added;
}

juce::Array<Entry> scan()
{
    // Anything an earlier version left in the download folder joins the library (it is the app's own folder, so moving is fine).
    const auto old = legacyFolder();

    if (old != root() && old.isDirectory())
    {
        for (const auto& f : old.findChildFiles (juce::File::findFiles, false, "*.nam"))
        {
            const auto note = readNote (f);
            const auto dir = root().getChildFile (tone3000::safeFileName (note.isObject() && note["title"].toString().isNotEmpty() ? note["title"].toString() : "Imported"));
            dir.createDirectory();
            const auto dest = dir.getChildFile (f.getFileName()).getNonexistentSibling (false);

            if (f.moveFileTo (dest) && tone3000::noteFor (f).existsAsFile())
                tone3000::noteFor (f).moveFileTo (tone3000::noteFor (dest));
        }
    }

    juce::Array<Entry> list;

    // A library of thousands is scanned every few seconds while the window is open, so what was read from a profile and its note is kept
    // until either file changes.
    struct Cached { juce::Time fileTime, noteTime; juce::int64 size = 0; Entry entry; };
    static juce::CriticalSection lock;
    static std::map<juce::String, Cached> cache;
    const juce::ScopedLock sl (lock);
    std::map<juce::String, Cached> kept;

    // One walk of the folder gives every profile's size and time and every note's time, with no further file calls for the ones that have not changed.
    struct Found { juce::File file; juce::Time time; juce::int64 size; };
    std::vector<Found> profiles;
    std::map<juce::String, juce::Time> noteTimes;

    for (const auto& where : { root(), cabinetRoot(), irRoot() })
    for (const auto& entry : juce::RangedDirectoryIterator (where, where != irRoot(), "*", juce::File::findFiles))   // the IR folder itself is read flat: its packs are under cabinetRoot
    {
        const auto name = entry.getFile().getFileName();
        const bool audio = name.endsWithIgnoreCase (".wav") || name.endsWithIgnoreCase (".aif") || name.endsWithIgnoreCase (".aiff") || name.endsWithIgnoreCase (".flac") || name.endsWithIgnoreCase (".ogg");

        if ((name.endsWithIgnoreCase (".nam") && where != irRoot()) || (audio && where != root()))
            profiles.push_back ({ entry.getFile(), entry.getModificationTime(), entry.getFileSize() });
        else if (name.endsWithIgnoreCase (".t3k.json"))
            noteTimes[entry.getFile().getFullPathName()] = entry.getModificationTime();
    }

    for (const auto& found : profiles)
    {
        const auto& f = found.file;
        const auto key = f.getFullPathName();
        const auto noteFile = tone3000::noteFor (f);
        const auto fileTime = found.time;
        const auto noteIt = noteTimes.find (noteFile.getFullPathName());
        const auto noteTime = noteIt != noteTimes.end() ? noteIt->second : juce::Time();

        if (const auto hit = cache.find (key); hit != cache.end() && hit->second.fileTime == fileTime && hit->second.noteTime == noteTime && hit->second.size == found.size)
        {
            list.add (hit->second.entry);
            kept[key] = hit->second;
            continue;
        }

        const auto note = readNote (f);
        Entry e;
        e.file = f;
        e.amp = folderLabel (f);
        e.model = note.isObject() && note["model"].toString().isNotEmpty() ? note["model"].toString() : f.getFileNameWithoutExtension();
        e.creator = note.isObject() ? note["creator"].toString() : juce::String();
        e.licence = note.isObject() ? note["license"].toString() : juce::String();
        e.source = note.isObject() ? note["source"].toString() : juce::String();
        e.toneId = note.isObject() ? note["tone_id"].toString() : juce::String();
        e.favorite = note.isObject() && (bool) note["favorite"];

        // The type: what the player set wins, then what TONE3000 called it, then what the file says about itself.
        if (! f.hasFileExtension (".nam"))
            e.gear = "cab";   // a cabinet IR
        else if (note.isObject() && note["gear_user"].toString().isNotEmpty())
        {
            e.gear = normaliseGear (note["gear_user"].toString());
            e.gearFromYou = true;
        }
        else
        {
            e.gear = note.isObject() ? normaliseGear (note["gear"].toString()) : juce::String();

            if (e.gear.isEmpty())
                e.gear = normaliseGear (gearInFile (f));
        }

        // The gain folder of an amp: what the player chose, else what the capture's name says, then its pack's title, then the profile's own tone type,
        // then its gain setting; when none of those says anything it stays in Not sorted.
        if (e.gear == "amp" || e.gear == "ampcab")
        {
            const auto chosen = note.isObject() ? note["gain_user"].toString() : juce::String();
            // A note made by copying from ToneGrid's folders names the folder it was in ("02 - Edge"): that is its gain folder, until the player moves it.
            const auto copied = note.isObject() ? note["tonegrid_gain_folder"].toString().fromFirstOccurrenceOf (" - ", false, false).trim() : juce::String();

            if (chosen.isNotEmpty())
            {
                e.gain = chosen == "Not sorted" ? juce::String() : chosen;
                e.gainHow = "you";
            }
            else if (gainGroups().contains (copied))
            {
                e.gain = copied;
                e.gainHow = "folder";
            }
            else if (const auto byName = gainFromWords (e.model); byName.isNotEmpty())
            {
                e.gain = byName;
                e.gainHow = "name";
            }
            else if (const auto byPack = gainFromWords (e.amp); byPack.isNotEmpty())
            {
                e.gain = byPack;
                e.gainHow = "pack";
            }
            else
            {
                const auto meta = metaInFile (f);

                if (meta.toneType == "clean" || meta.toneType == "crunch" || meta.toneType == "overdrive")
                {
                    e.gain = meta.toneType == "clean" ? "Clean" : "Crunch";
                    e.gainHow = "type";
                }
                else if (meta.gain >= 0.0 && meta.gain <= 1.0)
                {
                    e.gain = gainFromSetting (meta.gain);
                    e.gainHow = "gain";
                }
                else
                    e.gainHow = "none";
            }
        }

        list.add (e);
        Cached c;
        c.fileTime = fileTime; c.noteTime = noteTime; c.size = found.size; c.entry = e;
        kept[key] = c;
    }

    cache.swap (kept);

    struct Order
    {
        static int compareElements (const Entry& a, const Entry& b)
        {
            if (const int c = a.amp.compareNatural (b.amp); c != 0)
                return c;

            return a.model.compareNatural (b.model);
        }
    } order;

    list.sort (order);
    return list;
}

juce::StringArray gainGroups() { return { "Clean", "Edge", "Crunch", "Lead", "High Gain" }; }

juce::String gainFromWords (const juce::String& text)
{
    // Strongest words first: "Lead" beats "Crunch", which beats "Edge", which beats "Clean".
    static const struct { const char* group; std::regex words; } table[] =
    {
        { "High Gain", std::regex ("high[ _-]*gain|hi[ _-]*gain|\\bhg\\b|metal|brutal|saturat|djent|distortion|heavy") },
        { "Lead",      std::regex ("\\blead\\b|\\bsolo\\b") },
        { "Crunch",    std::regex ("crunch|rhythm|overdrive|\\bod\\d?\\b|\\bdrive\\b") },
        { "Edge",      std::regex ("edge|\\beob\\b|break[ _-]*up|low[ _-]*gain|semi[ _-]*clean") },
        { "Clean",     std::regex ("clean|clear|sparkle|jazz|pristine|glass|chime") },
    };

    const auto lower = text.toLowerCase().toStdString();

    for (const auto& row : table)
        if (std::regex_search (lower, row.words))
            return row.group;

    return {};
}

juce::String gainFromSetting (double g)
{
    return g < 0.30 ? "Clean" : g < 0.50 ? "Edge" : g < 0.68 ? "Crunch" : g < 0.76 ? "Lead" : "High Gain";
}

void setGain (const juce::File& file, const juce::String& group)
{
    auto note = readNote (file);
    auto* o = note.isObject() ? note.getDynamicObject() : new juce::DynamicObject();
    o->setProperty ("gain_user", group);
    writeNote (file, note.isObject() ? note : juce::var (o));
}

juce::String normaliseGear (const juce::String& text)
{
    const auto t = text.trim().toLowerCase().replaceCharacter ('-', '_').replaceCharacter (' ', '_');

    if (t.isEmpty())
        return {};

    if (t == "ampcab" || t == "amp_cab" || t == "amp_pedal_cab" || t == "full_rig" || t == "fullrig" || t == "rig" || t.contains ("cab"))
        return "ampcab";

    if (t == "pedal")
        return "pedal";

    if (t == "amp" || t == "preamp" || t == "pedal_amp")
        return "amp";

    return {};   // studio, outboard and anything else: not one of the three, so it shows as not set
}

juce::String gearLabel (const juce::String& gear)
{
    return gear == "ampcab" ? "Amp + cab" : gear == "amp" ? "Amp" : gear == "pedal" ? "Pedal" : gear == "cab" ? "Cabinet" : "Not set";
}

void setGear (const juce::File& file, const juce::String& gear)
{
    auto note = readNote (file);
    auto* o = note.isObject() ? note.getDynamicObject() : new juce::DynamicObject();
    o->setProperty ("gear_user", gear);
    writeNote (file, note.isObject() ? note : juce::var (o));
}

void setFavorite (const juce::File& file, bool favorite)
{
    auto note = readNote (file);
    auto* o = note.isObject() ? note.getDynamicObject() : new juce::DynamicObject();
    o->setProperty ("favorite", favorite);
    writeNote (file, note.isObject() ? note : juce::var (o));
}

bool recycle (const juce::File& file, juce::String& problem)
{
    if (! isInLibrary (file))
    {
        problem = "\"" + file.getFileName() + "\" is not in the library, so it was left alone.";
        return false;
    }

    if (! file.existsAsFile())
    {
        problem = "\"" + file.getFileName() + "\" is already gone.";
        return false;
    }

    const auto note = tone3000::noteFor (file);

    if (! file.moveToTrash())
    {
        problem = "Could not move \"" + file.getFileName() + "\" to the Recycle Bin.";
        return false;
    }

    if (note.existsAsFile())
        note.moveToTrash();

    const auto dir = file.getParentDirectory();

    if (dir != root() && dir.isDirectory() && dir.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
        dir.deleteFile();

    return true;
}

juce::File resolve (const juce::File& missing)
{
    if (missing == juce::File {} || missing.existsAsFile())
        return {};

    for (const auto& f : root().findChildFiles (juce::File::findFiles, true, "*.nam"))
        if (f.getFileName().equalsIgnoreCase (missing.getFileName()))
            return f;

    return {};
}
}
