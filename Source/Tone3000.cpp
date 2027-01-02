#include "Tone3000.h"
#include "NamLibrary.h"
#include <juce_cryptography/juce_cryptography.h>

namespace tone3000
{
static const char* const apiBase = "https://www.tone3000.com/api/v1";

juce::String base64Url (const void* data, size_t size)
{
    const juce::String standard = juce::Base64::toBase64 (data, size);
    return standard.replaceCharacter ('+', '-').replaceCharacter ('/', '_').trimCharactersAtEnd ("=");
}

static juce::String randomText (int length)
{
    static const char* const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";   // RFC 7636 unreserved characters
    juce::String s;
    auto& r = juce::Random::getSystemRandom();

    for (int i = 0; i < length; ++i)
        s << juce::String::charToString ((juce::juce_wchar) alphabet[(size_t) r.nextInt (66)]);

    return s;
}

juce::String makeVerifier() { return randomText (64); }
juce::String makeState()    { return randomText (32); }

juce::String challengeFor (const juce::String& verifier)
{
    const auto bytes = verifier.toRawUTF8();
    const juce::SHA256 hash (bytes, std::strlen (bytes));
    const auto raw = hash.getRawData();
    return base64Url (raw.getData(), raw.getSize());
}

juce::URL authorizeUrl (const juce::String& clientId, const juce::String& redirectUri, const juce::String& challenge,
                        const juce::String& state, const juce::String& gears, bool select)
{
    auto url = juce::URL (juce::String (apiBase) + "/oauth/authorize")
        .withParameter ("client_id", clientId)
        .withParameter ("redirect_uri", redirectUri)
        .withParameter ("response_type", "code")
        .withParameter ("code_challenge", challenge)
        .withParameter ("code_challenge_method", "S256")
        .withParameter ("state", state);

    if (select)   // prompt=select_tone opens TONE3000's catalogue; without a prompt it is plain sign-in
        url = url.withParameter ("prompt", "select_tone")
                 .withParameter ("format", "nam")
                 .withParameter ("gears", gears.isNotEmpty() ? gears : juce::String ("amp_amp-cab_pedal"));

    return url;
}

juce::URL authorizeUrlForTone (const juce::String& clientId, const juce::String& redirectUri, const juce::String& challenge, const juce::String& state,
                               const juce::String& gears, const juce::String& toneId, const juce::String& format)
{
    return juce::URL (juce::String (apiBase) + "/oauth/authorize")
        .withParameter ("client_id", clientId)
        .withParameter ("redirect_uri", redirectUri)
        .withParameter ("response_type", "code")
        .withParameter ("code_challenge", challenge)
        .withParameter ("code_challenge_method", "S256")
        .withParameter ("state", state)
        .withParameter ("prompt", "load_tone")
        .withParameter ("tone_id", toneId)
        .withParameter ("format", format.isNotEmpty() ? format : juce::String ("nam"))
        .withParameter ("gears", gears.isNotEmpty() ? gears : juce::String ("amp_amp-cab_pedal"));
}

Callback parseCallback (const juce::String& text, const juce::String& expectedState, bool wantTone)
{
    Callback c;
    auto query = text.fromFirstOccurrenceOf ("?", false, false).upToFirstOccurrenceOf (" ", false, false);
    juce::StringPairArray values;

    for (const auto& part : juce::StringArray::fromTokens (query, "&", ""))
    {
        const auto key = juce::URL::removeEscapeChars (part.upToFirstOccurrenceOf ("=", false, false));
        values.set (key, juce::URL::removeEscapeChars (part.fromFirstOccurrenceOf ("=", false, false)));
    }

    if (expectedState.isEmpty() || values["state"] != expectedState)
    {
        c.error = "The answer from TONE3000 did not carry the expected state, so it was ignored.";
        return c;
    }

    if (values["error"].isNotEmpty())
    {
        c.error = "TONE3000 said: " + values["error"];
        return c;
    }

    if (values["canceled"] == "true" || (wantTone && values["tone_id"].isEmpty()))
    {
        c.canceled = true;
        c.error = "Nothing was picked.";
        return c;
    }

    c.toneId = values["tone_id"];
    c.code = values["code"];
    c.ok = c.code.isNotEmpty();

    if (! c.ok)
        c.error = "TONE3000 did not sign you in (no code came back).";

    return c;
}

juce::String licenceText (const juce::String& code)
{
    if (code == "t3k")       return "TONE3000 licence: use it in software, do not pass it on";
    if (code == "cc-by")     return "CC BY: credit the creator";
    if (code == "cc-by-sa")  return "CC BY-SA: credit the creator, share alike";
    if (code == "cc-by-nc")  return "CC BY-NC: credit the creator, no commercial use";
    if (code == "cc-by-nc-sa") return "CC BY-NC-SA: credit the creator, no commercial use, share alike";
    if (code == "cc-by-nd")  return "CC BY-ND: credit the creator, no changes";
    if (code == "cc-by-nc-nd") return "CC BY-NC-ND: credit the creator, no commercial use, no changes";
    if (code == "cco")       return "CC0: no rights reserved";
    return code.isEmpty() ? "licence not stated" : code;
}

juce::String safeFileName (const juce::String& text)
{
    auto s = juce::File::createLegalFileName (text.trim()).replaceCharacters ("<>:\"/\\|?*", "---------").trim();
    s = s.substring (0, 80).trimCharactersAtEnd (". ");
    return s.isEmpty() ? juce::String ("tone") : s;
}

bool readTone (const juce::var& json, Tone& tone)
{
    const auto root = json.hasProperty ("data") && json["data"].isObject() ? json["data"] : json;

    if (! root.isObject() || root["id"].isVoid())
        return false;

    tone.id = root["id"].toString();
    tone.title = root["title"].toString();
    const auto user = root["user"];
    tone.creator = user["display_name"].toString().isNotEmpty() ? user["display_name"].toString() : user["username"].toString();
    tone.licence = root["license"].toString();
    tone.gear = root["gear"].toString();
    tone.format = root["format"].toString();
    tone.description = root["description"].toString().trim();

    if (const auto* images = root["images"].getArray(); images != nullptr && ! images->isEmpty())
        tone.imageUrl = images->getFirst().toString();

    tone.creatorAvatar = user["avatar_url"].toString();
    return true;
}

juce::String gearLabel (const juce::String& gear)
{
    if (gear == "amp-cab" || gear == "full-rig") return "AMP + CAB";
    if (gear == "outboard") return "OUTBOARD";
    return gear.toUpperCase().replaceCharacter ('-', ' ');
}

juce::String formatLabel (const juce::String& format)
{
    if (format == "aida-x") return "AIDA-X";
    if (format == "aa-snapshot") return "SNAPSHOT";
    return format.toUpperCase();
}

bool readPerson (const juce::var& json, Person& person)
{
    const auto root = json.hasProperty ("data") && json["data"].isObject() ? json["data"] : json;

    if (! root.isObject() || root["username"].isVoid())
        return false;

    person.name = root["display_name"].toString().isNotEmpty() ? root["display_name"].toString() : root["username"].toString();
    person.avatarUrl = root["avatar_url"].toString();
    return true;
}

Page readPage (const juce::var& json)
{
    Page page;
    const auto* list = json.getArray() != nullptr ? json.getArray() : json["data"].getArray();

    if (json.hasProperty ("page")) page.page = juce::jmax (1, (int) json["page"]);
    if (json.hasProperty ("total_pages")) page.totalPages = juce::jmax (1, (int) json["total_pages"]);

    if (list == nullptr)
        return page;

    for (const auto& t : *list)
    {
        if (t["id"].isVoid())
            continue;

        Listed l;
        l.id = t["id"].toString();
        l.title = t["title"].toString();
        l.gear = t["gear"].toString();
        l.format = t["format"].toString();

        if (const auto* images = t["images"].getArray(); images != nullptr && ! images->isEmpty())
            l.imageUrl = images->getFirst().toString();

        readPerson (t["user"], l.creator);
        page.tones.push_back (std::move (l));
    }

    return page;
}

void addModels (const juce::var& json, Tone& tone)
{
    const auto* list = json["data"].getArray();

    if (list == nullptr)
        return;

    for (const auto& m : *list)
    {
        if (m["model_url"].toString().isEmpty())
            continue;

        Choice c;
        c.modelName = m["name"].toString();
        c.size = m["size"].toString();
        c.url = m["model_url"].toString();
        c.architecture = m["architecture_version"].toString() == "1" ? 1 : 2;
        tone.models.push_back (std::move (c));
    }
}

// ---- Settings and the folder -------------------------------------------------------------------------------------
static juce::File dataFolder() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("shred-meOff"); }

juce::File Settings::file() { return dataFolder().getChildFile ("tone3000.json"); }

juce::String builtInClientId()
{
#ifdef SHRED_TONE3000_CLIENT_ID
    return juce::String (SHRED_TONE3000_CLIENT_ID).trim();
#else
    return {};
#endif
}

Settings Settings::load()
{
    Settings s;
    s.clientId = builtInClientId();
    const auto json = juce::JSON::parse (file());

    if (json.isObject())
    {
        if (const auto own = json["clientId"].toString().trim(); own.isNotEmpty())
            s.clientId = own;

        s.splashSeen = (bool) json["splashSeen"];

        if ((int) json["port"] > 1023)
            s.port = (int) json["port"];

        if (json["gears"].toString().isNotEmpty())
            s.gears = json["gears"].toString();
    }

    if (const auto env = juce::SystemStats::getEnvironmentVariable ("SHRED_TONE3000_CLIENT_ID", {}).trim(); env.isNotEmpty())
        s.clientId = env;

    return s;
}

void Settings::save() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("clientId", clientId == builtInClientId() ? juce::String() : clientId);   // the built-in key is never written out
    o->setProperty ("splashSeen", splashSeen);
    o->setProperty ("port", port);
    o->setProperty ("gears", gears);
    file().getParentDirectory().createDirectory();
    file().replaceWithText (juce::JSON::toString (juce::var (o)));
}

juce::File modelFolder() { return namlib::root(); }

juce::File noteFor (const juce::File& model) { return model.withFileExtension ("t3k.json"); }
juce::File imageFor (const juce::File& model) { return model.withFileExtension ("t3k.img"); }

juce::String attributionFor (const juce::File& model)
{
    const auto note = juce::JSON::parse (noteFor (model));

    if (! note.isObject())
        return {};

    return "tone by " + note["creator"].toString() + " (" + licenceText (note["license"].toString()) + ")";
}

// ---- The flow ----------------------------------------------------------------------------------------------------
Session::Session() : juce::Thread ("TONE3000") {}

Session::~Session()
{
    *alive = false;
    cancel();
    stopThread (4000);
}

bool Session::start (const Settings& s)
{
    if (isThreadRunning())
        return false;

    settings = s;
    stop = false;
    startThread();
    return true;
}

void Session::cancel()
{
    stop = true;
    { const juce::ScopedLock sl (choiceLock); choiceIndexes.clear(); }
    choiceMade.signal();
}

void Session::say (const juce::String& text)
{
    // A local log of the steps (no keys, no tokens, no codes), so a failed run can be looked at afterwards: <folder of the models>/../tone3000.log
    {
        const auto log = modelFolder().getSiblingFile ("tone3000.log");
        if (log.getSize() > 200 * 1024) log.deleteFile();
        log.appendText (juce::Time::getCurrentTime().toString (true, true) + "  " + text + "\n");
    }

    if (onStatus && ! stop)
        juce::MessageManager::callAsync ([cb = onStatus, text, alive = alive] { if (*alive) cb (text); });
}

bool Session::waitForCallback (int port, const juce::String& expectedState, Callback& result, int timeoutMs, const std::atomic<bool>& stopFlag, bool wantTone)
{
    juce::StreamingSocket listener;

    if (! listener.createListener (port, "127.0.0.1"))
    {
        result.error = "Could not listen on 127.0.0.1:" + juce::String (port) + " (is another program using that port?)";
        return false;
    }

    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

    while (! stopFlag && juce::Time::getMillisecondCounter() < end)
    {
        if (listener.waitUntilReady (true, 250) <= 0)
            continue;

        std::unique_ptr<juce::StreamingSocket> client (listener.waitForNextConnection());

        if (client == nullptr)
            continue;

        char buffer[4096] = {};
        int got = 0;

        while (got < (int) sizeof (buffer) - 1 && client->waitUntilReady (true, 1500) > 0)
        {
            const int n = client->read (buffer + got, (int) sizeof (buffer) - 1 - got, false);

            if (n <= 0)
                break;

            got += n;

            if (std::strstr (buffer, "\r\n") != nullptr)
                break;
        }

        const auto line = juce::String::fromUTF8 (buffer).upToFirstOccurrenceOf ("\r", false, false);   // "GET /callback?code=... HTTP/1.1"
        const auto target = line.fromFirstOccurrenceOf (" ", false, false);
        const bool isCallback = line.startsWith ("GET ") && target.startsWith ("/callback");
        const juce::String page = isCallback ? "<html><body style=\"font-family:sans-serif;background:#111;color:#eee;text-align:center;padding-top:15vh\"><h2>shred-meOff</h2><p>Got it. You can close this tab and go back to the app.</p></body></html>"
                                             : "not found";
        const juce::String reply = juce::String (isCallback ? "HTTP/1.1 200 OK" : "HTTP/1.1 404 Not Found")
                                 + "\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " + juce::String ((int) page.getNumBytesAsUTF8())
                                 + "\r\n\r\n" + page;
        client->write (reply.toRawUTF8(), (int) reply.getNumBytesAsUTF8());
        client->close();

        if (isCallback)
        {
            result = parseCallback (target, expectedState, wantTone);

            if (result.ok || result.canceled)
                return true;

            if (result.error.isNotEmpty() && ! result.error.contains ("expected state"))
                return false;   // a real answer that says no; a stray request with the wrong state is ignored
        }
    }

    result.error = stopFlag ? "Stopped." : "Timed out waiting for TONE3000.";
    return false;
}

juce::String Session::fetch (const juce::URL& url, const juce::String& bearer, bool post, int& status)
{
    status = 0;
    auto options = juce::URL::InputStreamOptions (post ? juce::URL::ParameterHandling::inPostData : juce::URL::ParameterHandling::inAddress)
                       .withConnectionTimeoutMs (20000)
                       .withStatusCode (&status)
                       .withHttpRequestCmd (post ? "POST" : "GET")
                       .withExtraHeaders (post ? "Content-Type: application/x-www-form-urlencoded\r\n"
                                               : "Accept: application/json\r\n" + (bearer.isNotEmpty() ? "Authorization: Bearer " + bearer + "\r\n" : juce::String()));

    if (auto in = url.createInputStream (options))
        return in->readEntireStreamAsString();

    return {};
}

void Session::run()
{
    const auto verifier = makeVerifier(), state = makeState();
    const auto redirect = settings.redirectUri();

    say ("Opening TONE3000 in your browser: sign in and pick a tone...");

    if (! authorizeUrlForTone (settings.clientId, redirect, challengeFor (verifier), state, settings.loadToneIsCabinet ? juce::String ("cab") : settings.gears, settings.loadToneId,
                               settings.loadToneIsCabinet ? juce::String ("ir") : juce::String ("nam")).launchInDefaultBrowser())
    {
        say ("Could not open your browser.");
        return;
    }

    Callback answer;

    if (! waitForCallback (settings.port, state, answer, 5 * 60 * 1000, stop, true))
    {
        say (answer.error);
        return;
    }

    if (answer.canceled)
    {
        say ("Nothing was picked.");
        return;
    }

    if (settings.loadToneId.isNotEmpty() && answer.toneId != settings.loadToneId)   // a private or removed tone can come back as a different one
    {
        say ("TONE3000 sent back a different tone (" + answer.toneId + ") than the one asked for (" + settings.loadToneId + "); nothing was downloaded.");
        return;
    }

    say ("TONE3000 sent you back with tone " + answer.toneId + "; signing in...");
    int status = 0;
    const auto tokenJson = juce::JSON::parse (fetch (juce::URL (juce::String (apiBase) + "/oauth/token")
                                                         .withPOSTData ("grant_type=authorization_code&code=" + juce::URL::addEscapeChars (answer.code, true)
                                                                        + "&code_verifier=" + juce::URL::addEscapeChars (verifier, true)
                                                                        + "&redirect_uri=" + juce::URL::addEscapeChars (redirect, true)
                                                                        + "&client_id=" + juce::URL::addEscapeChars (settings.clientId, true)),
                                                     {}, true, status));
    const auto token = tokenJson["access_token"].toString();
    say ("Sign-in answer: " + juce::String (status) + (token.isEmpty() ? ", no access token" : ", access token received"));

    if (token.isEmpty())
    {
        say ("TONE3000 did not accept the sign-in (answer " + juce::String (status) + "). Check the key in Browse TONE3000's setup.");
        return;
    }

    say ("Reading the tone...");
    Tone tone;

    if (! readTone (juce::JSON::parse (fetch (juce::URL (juce::String (apiBase) + "/tones/" + answer.toneId), token, false, status)), tone))
    {
        say ("Could not read that tone (answer " + juce::String (status) + ").");
        return;
    }

    const bool isIr = tone.format == "ir";

    if (tone.format.isNotEmpty() && tone.format != "nam" && ! isIr)
    {
        say ("That tone is neither a Neural Amp Modeler profile nor cabinet impulse responses (" + tone.format + ").");
        return;
    }

    if (isIr)   // cabinet impulse responses: no architecture to choose, one list (from TONE3000's API page; not yet tried against the real service)
        addModels (juce::JSON::parse (fetch (juce::URL (juce::String (apiBase) + "/models").withParameter ("tone_id", answer.toneId)
                                                 .withParameter ("page_size", "300"), token, false, status)), tone);
    else
    for (const char* arch : { "2", "1" })   // the A2 models and the A1 models are listed separately
        addModels (juce::JSON::parse (fetch (juce::URL (juce::String (apiBase) + "/models").withParameter ("tone_id", answer.toneId)
                                                 .withParameter ("page_size", "100").withParameter ("architecture", arch), token, false, status)), tone);

    say ("Found " + juce::String ((int) tone.models.size()) + " model(s) in \"" + tone.title + "\".");

    if (tone.models.empty())
    {
        say ("That tone has no models you can download (none listed for A2 or A1).");
        return;
    }

    if (stop)
        return;

    { const juce::ScopedLock sl (choiceLock); choiceIndexes.clear(); }
    choiceMade.reset();
    juce::MessageManager::callAsync ([this, tone, alive = alive]
    {
        if (! *alive || ! onChoose)
            return;

        onChoose (tone, [this, alive] (std::vector<int> indexes)
        {
            if (*alive) { { const juce::ScopedLock sl (choiceLock); choiceIndexes = std::move (indexes); } choiceMade.signal(); }
        });
    });

    while (! stop && ! choiceMade.wait (200)) {}

    std::vector<int> picks;
    { const juce::ScopedLock sl (choiceLock); picks = choiceIndexes; }
    picks.erase (std::remove_if (picks.begin(), picks.end(), [&] (int i) { return i < 0 || i >= (int) tone.models.size(); }), picks.end());

    if (stop || picks.empty())
    {
        say (stop ? "Stopped before anything was downloaded." : "Nothing downloaded: the list of models was closed without choosing one.");
        return;
    }

    downloadPicks (tone, picks, token, status);
}

// ---- Downloading several models: paced, retried, with progress ----------------------------------------------------------------
static juce::CriticalSection latestLock;
static Progress latestProgress;

Progress currentDownload()
{
    const juce::ScopedLock sl (latestLock);
    return latestProgress;
}

void Session::publish (bool finished)
{
    progress.finished = finished;
    progress.cancelled = finished && stop;
    { const juce::ScopedLock sl (latestLock); latestProgress = progress; }
    juce::MessageManager::callAsync ([cb = onProgress, p = progress, alive = alive] { if (*alive && cb) cb (p); });
}

void Session::retryFailed() { retryNow.signal(); }

void Session::paceRequests()
{
    // TONE3000 allows 100 requests a minute; a model is one request, so one every 1.2 seconds (50 a minute) leaves room for everything else the app asks.
    constexpr juce::uint32 gap = 1200;

    while (! stop)
    {
        const auto since = juce::Time::getMillisecondCounter() - lastRequest;

        if (lastRequest == 0 || since >= gap)
            break;

        juce::Thread::sleep ((int) juce::jmin<juce::uint32> (gap - since, 100));
    }

    lastRequest = juce::Time::getMillisecondCounter();
}

void Session::downloadPicks (const Tone& tone, const std::vector<int>& picks, const juce::String& token, int& status)
{
    const bool isIr = tone.format == "ir";
    existingByModel.clear();

    for (const auto& e : namlib::scan())   // one look at the library for the whole download, not one per file
        if (e.toneId == tone.id && (e.gear == "cab") == isIr)
            existingByModel[e.model] = e.file;

    haveExisting = true;
    progress = {};
    progress.pack = tone.title;
    progress.creator = tone.creator;
    progress.total = (int) picks.size();
    publish (false);

    std::vector<int> todo = picks;
    const auto started = juce::Time::getMillisecondCounter();

    for (;;)
    {
        for (size_t n = 0; n < todo.size() && ! stop; ++n)
        {
            const auto& pick = tone.models[(size_t) todo[n]];
            progress.current = pick.modelName;
            progress.waiting = {};
            say ("Downloading " + pick.modelName + " (" + juce::String (progress.done + progress.skipped + progress.failed + 1) + " of " + juce::String (progress.total) + ")...");
            publish (false);
            juce::String why;

            switch (fetchModel (tone, pick, token, status, alive, true, why))
            {
                case Outcome::done:    ++progress.done; break;
                case Outcome::skipped: ++progress.skipped; break;
                case Outcome::stopped: break;
                case Outcome::failed:
                    ++progress.failed;
                    progress.failures.push_back ({ todo[n], pick.modelName + (why.isNotEmpty() ? ": " + why : juce::String()) });
                    break;
            }
        }

        progress.current = {};
        progress.waiting = {};
        publish (true);

        if (stop || progress.failures.empty() || ! offerRetry)
            break;

        say (juce::String (progress.failed) + " file(s) did not come down; Retry failed in the download window tries them again.");
        retryNow.reset();

        bool retry = false;

        while (! stop && ! (retry = retryNow.wait (200)) && juce::Time::getMillisecondCounter() - started < 20 * 60 * 1000) {}   // the window stays ready to retry for a while

        if (stop || ! retry)
            break;

        todo.clear();

        for (const auto& f : progress.failures)
            todo.push_back (f.first);

        progress.failed = 0;
        progress.failures.clear();
        publish (false);
    }

    haveExisting = false;
}

bool Session::downloadModel (const Tone& tone, const Choice& pick, const juce::String& token, int& status, const std::shared_ptr<std::atomic<bool>>& alive)
{
    juce::String why;
    return fetchModel (tone, pick, token, status, alive, false, why) == Outcome::done;
}

Session::Outcome Session::fetchModel (const Tone& tone, const Choice& pick, const juce::String& token, int& status,
                                      const std::shared_ptr<std::atomic<bool>>& alive, bool skipExisting, juce::String& why)
{
    const bool isIr = tone.format == "ir";

    // A file of this tone and model that is already in the library is replaced in place, so a second download never duplicates it
    // and the favourite, type and gain folder the player set (kept in the note beside it) stay.
    juce::File existing;

    if (haveExisting)
    {
        if (const auto it = existingByModel.find (pick.modelName); it != existingByModel.end() && it->second.existsAsFile())
            existing = it->second;
    }
    else
        for (const auto& e : namlib::scan())
            if (e.toneId == tone.id && e.model == pick.modelName && (e.gear == "cab") == isIr)
            {
                existing = e.file;
                break;
            }

    if (skipExisting && existing != juce::File())
        return Outcome::skipped;

    auto folder = (isIr ? namlib::cabinetRoot() : modelFolder()).getChildFile (safeFileName (tone.title));   // the library groups by amp: one folder per tone
    folder.createDirectory();
    const auto target = existing != juce::File() ? existing : folder.getNonexistentChildFile (safeFileName (tone.creator + " - " + pick.modelName), isIr ? ".wav" : ".nam", false);
    const auto partial = target.withFileExtension ("part");
    const bool remote = pick.url.startsWithIgnoreCase ("http");
    bool fetched = false;

    for (int attempt = 0; attempt < 3 && ! stop && ! fetched; ++attempt)
    {
        if (attempt > 0)
        {
            // Too many requests, a busy server or a dropped connection: wait (as long as TONE3000 asks for, when it says) and try again.
            const int waitSeconds = retryAfterSeconds > 0 ? juce::jmin (retryAfterSeconds, 120) : (status == 429 ? 15 : 4) * attempt;
            retryAfterSeconds = 0;

            const int step = juce::jmax (1, backoffScaleMs / 10);   // a tenth of a "second" (the checks shorten the second)

            for (int tenths = waitSeconds * 10; tenths > 0 && ! stop; --tenths)
            {
                if (tenths % 10 == 0)
                {
                    progress.waiting = (status == 429 ? "TONE3000 asked us to slow down; trying again in " : "Trying again in ") + juce::String (tenths / 10) + " s";

                    if (haveExisting)
                        publish (false);
                }

                juce::Thread::sleep (step);
            }

            progress.waiting = {};

            if (haveExisting)
                publish (false);
        }

        if (stop)
            break;

        if (remote)
            paceRequests();

        juce::StringPairArray headers;
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (20000)   // also how long a stalled read waits
                           .withStatusCode (&status).withResponseHeaders (&headers).withExtraHeaders ("Authorization: Bearer " + token + "\r\n");
        status = 0;
        auto in = juce::URL (pick.url).createInputStream (options);
        juce::FileOutputStream out (partial);

        if (in == nullptr || status >= 400 || ! out.openedOk())
        {
            out.flush();
            partial.deleteFile();
            why = status > 0 ? "answer " + juce::String (status) : juce::String ("no answer");
            retryAfterSeconds = headers.getValue ("Retry-After", "0").getIntValue();

            if (status >= 400 && status < 500 && status != 429 && status != 408)
                break;   // a "no" that asking again will not change

            continue;
        }

        out.setPosition (0);
        out.truncate();
        char buffer[65536];
        juce::int64 total = 0;
        bool tooBig = false, broken = false;

        while (! stop)
        {
            const int n = in->read (buffer, sizeof (buffer));

            if (n < 0) { broken = true; break; }
            if (n == 0) break;

            out.write (buffer, (size_t) n);
            total += n;

            if (total > 200LL * 1024 * 1024)
            {
                tooBig = true;
                break;
            }
        }

        out.flush();
        const auto promised = headers.getValue ("Content-Length", "0").getLargeIntValue();

        if (tooBig)
        {
            partial.deleteFile();
            why = "far bigger than a model or an impulse response";
            say ("That file is far bigger than a model or an impulse response; stopped.");
            return Outcome::failed;
        }

        if (stop)
            break;

        if (broken || total == 0 || (promised > 0 && total < promised))
        {
            partial.deleteFile();
            why = "the connection dropped";
            status = 0;
            continue;
        }

        fetched = true;
    }

    if (! fetched || stop || partial.getSize() == 0 || ! (target.deleteFile() || ! target.existsAsFile()) || ! partial.moveFileTo (target))
    {
        partial.deleteFile();

        if (stop)
            return Outcome::stopped;

        if (why.isEmpty())
            why = "could not be saved";

        say ("Download failed: " + pick.modelName + " (" + why + ").");
        return Outcome::failed;
    }

    // Keep whatever the player already set in the note (favourite, type, gain folder); refresh what TONE3000 says.
    const auto before = juce::JSON::parse (noteFor (target));
    auto* note = before.isObject() && before.getDynamicObject() != nullptr ? before.getDynamicObject() : new juce::DynamicObject();
    note->setProperty ("creator", tone.creator);
    note->setProperty ("title", tone.title);
    note->setProperty ("model", pick.modelName);
    note->setProperty ("license", tone.licence);
    note->setProperty ("gear", isIr ? juce::String ("cab") : tone.gear);
    note->setProperty ("tone_id", tone.id);
    note->setProperty ("format", tone.format);
    note->setProperty ("image", tone.imageUrl);
    note->setProperty ("source", "https://www.tone3000.com");
    noteFor (target).replaceWithText (juce::JSON::toString (before.isObject() ? before : juce::var (note)));

    if (tone.imageUrl.startsWithIgnoreCase ("https://"))   // the tone's picture, kept beside the model so the loaded tone can show it without the network
    {
        if (imagePicture != tone.imageUrl)   // one tone, one picture: fetched once, however many of its models come down
        {
            imagePicture = tone.imageUrl;
            imageBytes.reset();
            int imageStatus = 0;
            auto imageOptions = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (15000).withStatusCode (&imageStatus);

            if (auto in = juce::URL (tone.imageUrl).createInputStream (imageOptions); in != nullptr && imageStatus < 400)
                in->readIntoMemoryBlock (imageBytes, 8 * 1024 * 1024);
        }

        if (imageBytes.getSize() > 0)
            imageFor (target).replaceWithData (imageBytes.getData(), imageBytes.getSize());
    }

    juce::MessageManager::callAsync ([cb = onDownloaded, target, tone, pick, alive = alive] { if (*alive && cb) cb (target, tone, pick); });
    return Outcome::done;
}


// ---- The browse window's connection ---------------------------------------------------------------------------------------
Browser::Browser() = default;

Browser::~Browser()
{
    *alive = false;
    cancel();
    wake.signal();
    stopThread (4000);   // before the members the thread uses are gone
}

void Browser::post (std::function<void()> job)
{
    { const juce::ScopedLock sl (jobLock); jobs.push_back (std::move (job)); }
    wake.signal();
}

bool Browser::signIn (bool select, Callback& answer)
{
    const auto verifier = makeVerifier(), state = makeState();
    const auto redirect = settings.redirectUri();

    if (! authorizeUrl (settings.clientId, redirect, challengeFor (verifier), state, settings.gears, select).launchInDefaultBrowser())
    {
        say ("Could not open your browser.");
        return false;
    }

    if (! waitForCallback (settings.port, state, answer, 5 * 60 * 1000, stop, select))
    {
        say (answer.error);
        return false;
    }

    if (answer.canceled)
    {
        say (select ? "Nothing was picked." : "Sign-in was closed.");
        return false;
    }

    int status = 0;
    const auto tokenJson = juce::JSON::parse (fetch (juce::URL (juce::String (apiBase) + "/oauth/token")
                                                         .withPOSTData ("grant_type=authorization_code&code=" + juce::URL::addEscapeChars (answer.code, true)
                                                                        + "&code_verifier=" + juce::URL::addEscapeChars (verifier, true)
                                                                        + "&redirect_uri=" + juce::URL::addEscapeChars (redirect, true)
                                                                        + "&client_id=" + juce::URL::addEscapeChars (settings.clientId, true)),
                                                     {}, true, status));
    accessToken = tokenJson["access_token"].toString();
    refreshToken = tokenJson["refresh_token"].toString();
    expiresAt = juce::Time::getMillisecondCounter() + (juce::uint32) (juce::jmax (60, (int) tokenJson["expires_in"]) * 1000);

    if (accessToken.isEmpty())
    {
        say ("TONE3000 did not accept the sign-in (answer " + juce::String (status) + "). Check the app's key.");
        return false;
    }

    return true;
}

bool Browser::ensureToken()
{
    if (accessToken.isNotEmpty() && juce::Time::getMillisecondCounter() + 30000 < expiresAt)
        return true;

    if (refreshToken.isNotEmpty())
    {
        int status = 0;
        const auto json = juce::JSON::parse (fetch (juce::URL (juce::String (apiBase) + "/oauth/token")
                                                        .withPOSTData ("grant_type=refresh_token&refresh_token=" + juce::URL::addEscapeChars (refreshToken, true)
                                                                       + "&client_id=" + juce::URL::addEscapeChars (settings.clientId, true)),
                                                    {}, true, status));

        if (json["access_token"].toString().isNotEmpty())
        {
            accessToken = json["access_token"].toString();
            refreshToken = json["refresh_token"].toString().isNotEmpty() ? json["refresh_token"].toString() : refreshToken;
            expiresAt = juce::Time::getMillisecondCounter() + (juce::uint32) (juce::jmax (60, (int) json["expires_in"]) * 1000);
            return true;
        }
    }

    Callback again;
    return signIn (false, again);   // the refresh token ran out: sign in again (the browser is normally still signed in)
}

bool Browser::readToneAndModels (const juce::String& id, Tone& tone)
{
    int status = 0;

    if (! readTone (juce::JSON::parse (fetch (juce::URL (juce::String (apiBase) + "/tones/" + id), accessToken, false, status)), tone))
        return false;

    for (const char* arch : { "2", "1" })
        addModels (juce::JSON::parse (fetch (juce::URL (juce::String (apiBase) + "/models").withParameter ("tone_id", id)
                                                 .withParameter ("page_size", "100").withParameter ("architecture", arch), accessToken, false, status)), tone);

    return true;
}

void Browser::run()
{
    say ("Opening TONE3000 in your browser to sign in...");
    Callback answer;

    if (! signIn (false, answer))
        return;

    int status = 0;
    Person me;

    if (readPerson (juce::JSON::parse (fetch (juce::URL (juce::String (apiBase) + "/user"), accessToken, false, status)), me))
        juce::MessageManager::callAsync ([cb = onUser, me, alive = alive] { if (*alive && cb) cb (me); });

    say ("Signed in.");

    while (! stop)
    {
        std::vector<std::function<void()>> todo;
        { const juce::ScopedLock sl (jobLock); todo.swap (jobs); }

        for (auto& job : todo)
            if (! stop)
                job();

        if (todo.empty())
            wake.wait (250);
    }
}

void Browser::requestList (ListKind kind, int page)
{
    post ([this, kind, page]
    {
        if (! ensureToken())
            return;

        static const char* paths[] = { "favorited", "created", "downloaded", "trending", "latest" };
        auto url = juce::URL (juce::String (apiBase) + "/tones/" + paths[(int) kind]);

        if (kind != ListKind::trending && kind != ListKind::latest)
            url = url.withParameter ("page", juce::String (page)).withParameter ("page_size", "24");

        int status = 0;
        const auto json = juce::JSON::parse (fetch (url, accessToken, false, status));
        const auto result = readPage (json);

        if (status >= 400 || (result.tones.empty() && ! json.isObject() && ! json.isArray()))
            say ("Could not read that list (answer " + juce::String (status) + ").");

        juce::MessageManager::callAsync ([cb = onList, kind, result, alive = alive] { if (*alive && cb) cb (kind, result); });
    });
}

void Browser::requestTone (const juce::String& toneId)
{
    post ([this, toneId]
    {
        if (! ensureToken())
            return;

        Tone tone;

        if (! readToneAndModels (toneId, tone))
        {
            say ("Could not read that tone.");
            juce::MessageManager::callAsync ([cb = onFailed, toneId, alive = alive] { if (*alive && cb) cb (toneId); });
            return;
        }

        juce::MessageManager::callAsync ([cb = onTone, tone, alive = alive] { if (*alive && cb) cb (tone); });
    });
}

void Browser::requestPicture (const juce::String& url)
{
    if (! url.startsWithIgnoreCase ("https://"))
        return;

    post ([this, url]
    {
        int status = 0;
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (15000).withStatusCode (&status);
        juce::MemoryBlock bytes;

        if (auto in = juce::URL (url).createInputStream (options); in != nullptr && status < 400)
            in->readIntoMemoryBlock (bytes, 8 * 1024 * 1024);

        if (bytes.getSize() > 0)
            juce::MessageManager::callAsync ([cb = onPicture, url, bytes, alive = alive] { if (*alive && cb) cb (url, bytes); });
    });
}

void Browser::requestSelect()
{
    post ([this]
    {
        say ("Opening TONE3000 in your browser: browse the whole catalogue and pick a tone...");
        Callback answer;

        if (! signIn (true, answer))
            return;

        Tone tone;

        if (! readToneAndModels (answer.toneId, tone))
        {
            say ("Could not read that tone.");
            return;
        }

        juce::MessageManager::callAsync ([cb = onTone, tone, alive = alive] { if (*alive && cb) cb (tone); });
    });
}

void Browser::requestDownload (const Tone& tone, int modelIndex)
{
    post ([this, tone, modelIndex]
    {
        if (modelIndex < 0 || modelIndex >= (int) tone.models.size() || ! ensureToken())
            return;

        int status = 0;
        const auto& pick = tone.models[(size_t) modelIndex];
        say ("Downloading " + pick.modelName + "...");

        if (downloadModel (tone, pick, accessToken, status, alive))
            say ("Downloaded " + pick.modelName + " by " + tone.creator + " (" + licenceText (tone.licence) + ")");
    });
}
}
