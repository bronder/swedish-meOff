/*
    NamLibrary.h -- the user's collection of Neural Amp Modeler profiles, kept in one folder of the app's own data:

        <app data>/shred-meOff/NAM Profiles/<amp or tone name>/<model>.nam
                                                              /<model>.t3k.json     (the note beside it: creator, licence, source, favourite)

    Everything downloaded through Browse TONE3000 lands here, and every profile loaded from somewhere else on the PC is copied here (the original is
    never moved, changed or deleted), so a profile found once can be found again without a file chooser. Only files inside this folder are ever
    removed, and they go to the Recycle Bin.
*/
#pragma once

#include <juce_core/juce_core.h>

namespace namlib
{
struct Entry
{
    juce::File file;
    juce::String amp;        // the group: the folder name
    juce::String model;      // what is shown for the profile
    juce::String creator, licence, source;
    bool favorite = false;
    juce::String gear;       // "ampcab", "amp", "pedal", or empty when nobody has said; "cab" for a cabinet IR (a .wav)
    bool gearFromYou = false;
    juce::String toneId;     // the TONE3000 tone it came from, when its note says
    juce::String gain;       // the gain folder of an amp: "Clean", "Edge", "Crunch", "Lead", "High Gain", or empty (Not sorted)
    juce::String gainHow;    // where it came from: "you", "name", "pack" (the pack's title), "type" (the profile's own tone type), "gain" (its gain setting), or "none"
};

/** "ampcab", "amp" or "pedal" from what TONE3000 or a .nam file's own info calls it ("full-rig", "amp_cab", "preamp", "pedal_amp"...); empty when it is not one of those. */
juce::String normaliseGear (const juce::String& text);
juce::String gearLabel (const juce::String& gear);      // "Amp + cab", "Amp", "Pedal" or "Not set"

/** The gain folders of amps, in order. */
juce::StringArray gainGroups();

/** What the words say: "Clean", "Edge", "Crunch", "Lead" or "High Gain", or empty. Used on a capture's name, then on its pack's title. */
juce::String gainFromWords (const juce::String& text);

/** The gain folder a profile's gain setting (0 to 1, as its file records it) belongs to. */
juce::String gainFromSetting (double gain);

/** Moves a capture to a gain folder (one of gainGroups(), or "Not sorted"); an empty string goes back to the automatic choice. */
void setGain (const juce::File& file, const juce::String& group);

/** Records the type the player chose for a profile (an empty string clears the choice, so TONE3000's or the file's own answer shows again). */
void setGear (const juce::File& file, const juce::String& gear);

/** Where cabinet IRs from packs are kept: a "Cabinet packs" folder inside the IR folder (SHRED_IR_FOLDER moves it, as for the app). The cab page's own list only shows files directly in the IR folder, so these do not crowd it; the library window loads them. */
juce::File cabinetRoot();

/** The player's own impulse responses: the IR folder itself (files directly in it; the cabinet packs are in a folder inside it). They show in Cabinets too. */
juce::File irRoot();

/** The library folder. SHRED_NAM_LIBRARY (or the older SHRED_TONE3000_FOLDER) points it somewhere else; the tests use that. */
juce::File root();

bool isInLibrary (const juce::File& file);

/** Every profile in the library, grouped by amp and sorted by name, and every cabinet IR in the cabinet packs folder (gear "cab"). Also moves anything left in the old "TONE3000" download folder in. */
juce::Array<Entry> scan();

/** The name of the group a profile from somewhere else belongs to: its folder's name, unless that is a catch-all folder like Downloads. */
juce::String ampNameFor (const juce::File& source);

/** Copies a profile into the library (a copy already there, same name and size, is reused). `result` is the library file. A file that is already in the library is returned as it is. */
bool importFile (const juce::File& source, juce::File& result, juce::String& problem);

/** Copies every .nam under a folder in, and every IR (.wav) in a cabinet pack folder (one with a .tonegrid-cabinet.json). TONE3000 pack folders keep their creator, licence, type and link. Returns how many were added; `already` counts the ones that were there. */
int importFolder (const juce::File& folder, int& already);

void setFavorite (const juce::File& file, bool favorite);

/** Moves a library file and its note to the Recycle Bin. Refuses anything outside the library. */
bool recycle (const juce::File& file, juce::String& problem);

/** A saved rig may point at a profile that has since moved or been removed from where it was: the library file of the same name, or an empty File. */
juce::File resolve (const juce::File& missing);
}
