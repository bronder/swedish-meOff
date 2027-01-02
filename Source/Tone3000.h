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
#include <map>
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
                        const juce::String& state, const juce::String& gears = "amp_amp-cab_pedal", bool select = true);

/** The address that sends the browser straight to one known tone (TONE3000's Load Tone flow), for the recommended packs: format "nam" or "ir", gears "cab" for cabinets. */
juce::URL authorizeUrlForTone (const juce::String& clientId, const juce::String& redirectUri, const juce::String& challenge, const juce::String& state,
                               const juce::String& gears, const juce::String& toneId, const juce::String& format = "nam");

struct Callback
{
    bool ok = false, canceled = false;
    juce::String toneId, code, error;
};

/** What TONE3000 sent back to the redirect address ("code=...&state=...&tone_id=..."). A wrong `state` is refused. */
Callback parseCallback (const juce::String& queryOrPath, const juce::String& expectedState, bool wantTone = true);

juce::String licenceText (const juce::String& code);                    // "t3k" -> a line the player can read
juce::String safeFileName (const juce::String& text);

struct Choice
{
    juce::String modelName, size, url;
    int architecture = 2;                                                // 1 or 2
};

struct Person
{
    juce::String name, avatarUrl;      // display name when the creator is verified, otherwise the username
};

struct Tone
{
    juce::String id, title, creator, licence, gear, format, description, imageUrl, creatorAvatar;
    std::vector<Choice> models;
};

/** Reads the answers of GET /tones/{id} and GET /models?tone_id=... (field names as the docs write them). */
bool readTone (const juce::var& toneJson, Tone& tone);
void addModels (const juce::var& modelsJson, Tone& tone);

// ---- What the tone lists and the details view show (TONE3000's design requirements) ----------------------------------
struct Listed
{
    juce::String id, title, gear, format, imageUrl;
    Person creator;
};

struct Page
{
    std::vector<Listed> tones;
    int page = 1, totalPages = 1;
};

enum class ListKind { favorites, created, downloaded, trending, latest };

juce::String gearLabel (const juce::String& gear);      // "amp-cab" -> "AMP + CAB"
juce::String formatLabel (const juce::String& format);  // "nam" -> "NAM", "ir" -> "IR"
bool readPerson (const juce::var& userJson, Person& person);   // GET /user or a tone's embedded user
Page readPage (const juce::var& listJson);              // { data: [...], page, total_pages } (favorited, created, downloaded, search) or { data: [...] } / [...] (trending, latest)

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
juce::File imageFor (const juce::File& model);                                 // the tone's picture as downloaded (any image format), or a file that does not exist
juce::String attributionFor (const juce::File& model);                   // "tone by <creator> (<licence>)" or empty

/** How a download of several models is going (pack name, counts, what is being fetched now, what failed). */
struct Progress
{
    juce::String pack, creator, current, waiting;   // `waiting` says why nothing is moving for a moment (asked to slow down, trying again)
    int total = 0, done = 0, skipped = 0, failed = 0;
    bool finished = false, cancelled = false;
    std::vector<std::pair<int, juce::String>> failures;   // the model's index in the tone, and its name with the reason
    int handled() const { return done + skipped + failed; }
};

/** The latest progress of the download in hand (any thread), for a strip in the library window. */
Progress currentDownload();

// ---- The flow ------------------------------------------------------------------------------------------------------
class Session : protected juce::Thread
{
public:
    Session();
    ~Session() override;

    // All callbacks arrive on the message thread.
    std::function<void (const juce::String&)> onStatus;                                  // progress or a reason it stopped
    std::function<void (const Tone&, std::function<void (std::vector<int>)> pick)> onChoose;   // pick (the indexes ticked) or pick ({}) to give up
    std::function<void (const juce::File&, const Tone&, const Choice&)> onDownloaded;
    std::function<void (const Progress&)> onProgress;                                    // every file of a download of several models

    bool start (const Settings&);
    void retryFailed();                                                                  // after a download with failures: try those again
    void cancel();
    bool running() const { return isThreadRunning(); }

    // Exposed so the checks can drive the same code with a fake browser: where the loopback listener waits.
    static bool waitForCallback (int port, const juce::String& expectedState, Callback& result, int timeoutMs,
                                 const std::atomic<bool>& stop, bool wantTone = true);

    // Exposed so the checks can drive it with a local file as the "download".
    bool downloadModel (const Tone&, const Choice&, const juce::String& token, int& status, const std::shared_ptr<std::atomic<bool>>& alive);

protected:
    enum class Outcome { done, skipped, failed, stopped };

    void run() override;
    void say (const juce::String&);
    void downloadPicks (const Tone&, const std::vector<int>& picks, const juce::String& token, int& status);
    Outcome fetchModel (const Tone&, const Choice&, const juce::String& token, int& status, const std::shared_ptr<std::atomic<bool>>& alive, bool skipExisting, juce::String& why);
    void publish (bool finished);
    void paceRequests();
    juce::String fetch (const juce::URL&, const juce::String& bearer, bool post, int& status);

    Settings settings;
    std::atomic<bool> stop { false };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    juce::WaitableEvent choiceMade, retryNow;
    juce::CriticalSection choiceLock;
    std::vector<int> choiceIndexes;
    Progress progress;
    std::map<juce::String, juce::File> existingByModel;   // the library's files of the tone being downloaded, read once
    bool haveExisting = false;
    juce::uint32 lastRequest = 0;
    int retryAfterSeconds = 0;
    int backoffScaleMs = 1000;   // how long one "second" of waiting before a retry is (the checks shorten it)
    bool offerRetry = true;      // after failures, stay ready for Retry failed (the checks turn it off)
    juce::String imagePicture;
    juce::MemoryBlock imageBytes;
};

/** The browse window's connection: signs the player in once (standard authorization, no tone picked yet), then answers
    requests one at a time on its own thread. All callbacks arrive on the message thread. Tokens live in memory only. */
class Browser : public Session
{
public:
    Browser();
    ~Browser() override;

    std::function<void (const Person&)> onUser;
    std::function<void (ListKind, const Page&)> onList;
    std::function<void (const Tone&)> onTone;                                   // a tone with its models listed
    std::function<void (const juce::String& url, const juce::MemoryBlock&)> onPicture;   // the raw bytes of an image (tone picture, avatar)
    std::function<void (const juce::String& id)> onFailed;                      // a tone or list that could not be read

    void requestList (ListKind, int page);
    void requestTone (const juce::String& toneId);
    void requestPicture (const juce::String& url);
    void requestSelect();                                                       // TONE3000's own catalogue in the browser: the tone picked arrives in onTone
    void requestDownload (const Tone&, int modelIndex);                         // onDownloaded fires when it is on disk

protected:
    void run() override;

private:
    bool signIn (bool select, Callback& answer);
    bool ensureToken();
    bool readToneAndModels (const juce::String& id, Tone& tone);
    void post (std::function<void()> job);

    juce::String accessToken, refreshToken;
    juce::uint32 expiresAt = 0;
    juce::CriticalSection jobLock;
    std::vector<std::function<void()>> jobs;
    juce::WaitableEvent wake;
};
}
