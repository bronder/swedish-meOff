/*
    Tone3000.h -- "Browse TONE3000": pick a Neural Amp Modeler tone on tone3000.com and download the model the player chooses.

    Uses TONE3000's "Select" flow (https://www.tone3000.com/api): the player's browser opens TONE3000's own catalogue, the
    player picks a tone, TONE3000 redirects to a loopback address this app listens on, and the app downloads only the model
    the player then chooses. Sign-in is OAuth with PKCE; only the PUBLISHABLE key (a public client id) is ever used. There is
    no secret key anywhere in this app or its repository, and no token is written to disk (each pick signs in afresh).
*/
#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace tone3000
{
// ---- Pure helpers (all covered by tests) ---------------------------------------------------------------------------
juce::String base64Url (const void* data, size_t size);                 // RFC 4648 section 5, no padding
juce::String makeVerifier();                                            // 64 random URL-safe characters
juce::String challengeFor (const juce::String& verifier);               // base64url (SHA-256 (verifier))
juce::String makeState();

/** The address the player's browser is sent to. `prompt=select_tone` opens TONE3000's catalogue browser. */
juce::URL authorizeUrl (const juce::String& clientId, const juce::String& redirectUri, const juce::String& challenge,
                        const juce::String& state, const juce::String& gears = "amp_amp-cab_pedal", const juce::String& toneId = {}, const juce::String& format = "nam");

struct Callback
{
    bool ok = false, canceled = false;
    juce::String toneId, code, error;
};

/** What TONE3000 sent back to the redirect address ("code=...&state=...&tone_id=..."). A wrong `state` is refused. */
Callback parseCallback (const juce::String& queryOrPath, const juce::String& expectedState);

juce::String licenceText (const juce::String& code);                    // "t3k" -> a line the player can read
juce::String safeFileName (const juce::String& text);

struct Choice
{
    juce::String modelName, size, url;
    int architecture = 2;                                                // 1 or 2
};

struct Tone
{
    juce::String id, title, creator, licence, gear, format;
    std::vector<Choice> models;
};

/** Reads the answers of GET /tones/{id} and GET /models?tone_id=... (field names as the docs write them). */
bool readTone (const juce::var& toneJson, Tone& tone);
void addModels (const juce::var& modelsJson, Tone& tone);

/** The app's own publishable key, set at build time with -DSHRED_TONE3000_CLIENT_ID=... (empty when none was given). It is the public
    client id TONE3000 says is safe to ship in an app; the Secret key is never used or stored anywhere in this app. */
juce::String builtInClientId();

struct Settings
{
    juce::String clientId;      // the publishable key: the app's own (built in, see builtInClientId), or one the player pasted or set in the environment
    bool splashSeen = false;    // the partnership splash has been shown and continued past once
    int port = 53682;           // the loopback port the redirect address uses
    bool loadToneIsCabinet = false;   // not saved: the tone asked for is a pack of cabinet impulse responses (format ir), not NAM profiles
    juce::String loadToneId;    // not saved: when set, the browser is sent straight to this tone (TONE3000's Load Tone flow) instead of the catalogue
    juce::String gears = "amp_amp-cab_pedal";   // which kinds of tone the catalogue shows: "amp-cab", "amp", "pedal", or all three joined by _
    juce::String redirectUri() const { return "http://127.0.0.1:" + juce::String (port) + "/callback"; }
    static juce::File file();
    static Settings load();     // SHRED_TONE3000_CLIENT_ID overrides the file, which overrides the built-in key
    void save() const;
};

/** Where downloaded models are kept, and the note beside each with the creator's name and licence. */
juce::File modelFolder();
juce::File noteFor (const juce::File& model);
juce::String attributionFor (const juce::File& model);                   // "tone by <creator> (<licence>)" or empty

// ---- The flow ------------------------------------------------------------------------------------------------------
class Session : private juce::Thread
{
public:
    Session();
    ~Session() override;

    // All callbacks arrive on the message thread.
    std::function<void (const juce::String&)> onStatus;                                  // progress or a reason it stopped
    std::function<void (const Tone&, std::function<void (std::vector<int>)> pick)> onChoose;   // pick (the indexes ticked) or pick ({}) to give up
    std::function<void (const juce::File&, const Tone&, const Choice&)> onDownloaded;

    bool start (const Settings&);
    void cancel();
    bool running() const { return isThreadRunning(); }

    // Exposed so the checks can drive the same code with a fake browser: where the loopback listener waits.
    static bool waitForCallback (int port, const juce::String& expectedState, Callback& result, int timeoutMs,
                                 const std::atomic<bool>& stop);

    // Exposed so the checks can drive it with a local file as the "download".
    bool downloadModel (const Tone&, const Choice&, const juce::String& token, int& status, const std::shared_ptr<std::atomic<bool>>& alive);

private:
    void run() override;
    void say (const juce::String&);
    juce::String fetch (const juce::URL&, const juce::String& bearer, bool post, int& status);

    Settings settings;
    std::atomic<bool> stop { false };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    juce::WaitableEvent choiceMade;
    juce::CriticalSection choiceLock;
    std::vector<int> choiceIndexes;
};
}
