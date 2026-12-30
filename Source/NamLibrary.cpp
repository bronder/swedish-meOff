#include "NamLibrary.h"

#include "Tone3000.h"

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
    return parent == root() ? juce::String ("Other") : parent.getFileName();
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

bool isInLibrary (const juce::File& file)
{
    return file != juce::File {} && file.isAChildOf (root());
}

juce::String ampNameFor (const juce::File& source)
{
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
    writeNote (dest, juce::var (note));
    result = dest;
    return true;
}

int importFolder (const juce::File& folder, int& already)
{
    int added = 0;
    already = 0;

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

    for (const auto& f : root().findChildFiles (juce::File::findFiles, true, "*.nam"))
    {
        const auto note = readNote (f);
        Entry e;
        e.file = f;
        e.amp = folderLabel (f);
        e.model = note.isObject() && note["model"].toString().isNotEmpty() ? note["model"].toString() : f.getFileNameWithoutExtension();
        e.creator = note.isObject() ? note["creator"].toString() : juce::String();
        e.licence = note.isObject() ? note["license"].toString() : juce::String();
        e.source = note.isObject() ? note["source"].toString() : juce::String();
        e.favorite = note.isObject() && (bool) note["favorite"];
        list.add (e);
    }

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
