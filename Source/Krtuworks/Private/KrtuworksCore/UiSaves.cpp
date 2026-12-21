#include "UiSaves.h"

#include "Infrastructure.h"
#include "UiScreens.h"

namespace krtu::detail
{
SaveChoice UiSaves::save(const std::string& slot, const std::string& bytes, const std::optional<std::string>& base, const std::string& name)
{
    std::optional<FileVersion> current;
    try
    {
        SaveChoice saved;
        saved.version = context_.client().saveFile(slot, bytes, base);
        return saved;
    }
    catch (const Error& err)
    {
        if (err.code() != "file_conflict" || !err.details()["current"].isObject()) throw;
        current = FileVersion::fromJson(err.details()["current"]);
    }
    return chooseSave(slot, bytes, *current, name);
}

SaveCard UiSaves::card(const std::string& label, const std::string& savedAt, std::int64_t sizeBytes, const std::string& slot, const std::optional<std::string>& bytes) const
{
    const UiOptions& options = context_.options();
    SaveCard made;
    made.label = label;
    if (bytes && options.describeSave)
    {
        try
        {
            made.summary = options.describeSave(slot, *bytes);
        }
        catch (...)
        {
            made.summary.reset();
        }
    }
    const std::int64_t now = context_.nowMs();
    const auto at = parseTimeMs(savedAt);
    made.when = savedWhen(savedAt, now, context_.offsetAt(at.value_or(now)), context_.offsetAt(now), options.locale, options.texts);
    made.size = fileSize(sizeBytes);
    return made;
}

SaveChoice UiSaves::chooseSave(const std::string& slot, const std::string& bytes, const FileVersion& current, const std::string& name)
{
    std::lock_guard<std::recursive_mutex> lock(context_.flow());
    Client& client = context_.client();
    FileVersion seen = current;
    const auto owner = context_.playerSubject();
    try
    {
        for (;;)
        {
            const auto read = client.readFile(slot);
            context_.assertSamePlayer(owner);
            if (!read || !read->versionId)
            {
                SaveChoice saved;
                saved.version = client.saveFile(slot, bytes, std::nullopt);
                return saved;
            }
            FileVersion there = seen;
            there.id = *read->versionId;
            there.generation = read->generation;
            there.savedAt = read->savedAt;
            there.sizeBytes = static_cast<std::int64_t>(read->bytes.size());
            const std::int64_t now = context_.nowMs();
            SaveCard hereCard = card(context_.t("conflict.here"), isoFromMs(now), static_cast<std::int64_t>(bytes.size()), slot, bytes);
            const std::string thereLabel = there.platform ? context_.t("conflict.there") + " \xC2\xB7 " + context_.platformName(*there.platform) : context_.t("conflict.there");
            SaveCard thereCard = card(thereLabel, there.savedAt, there.sizeBytes, slot, read->bytes);
            const auto thereMs = parseTimeMs(there.savedAt);
            // The server's save time is read against the server's clock: a device clock that is off must not make the
            // older save "Newer" (the one the player is steered to keep).
            const bool hereNewer = thereMs && now + client.serverOffsetMs().value_or(0) >= *thereMs;
            hereCard.newer = hereNewer;
            thereCard.newer = !hereNewer;
            const UiAnswer answer = context_.ask(conflictScreen(name.empty() ? slot : name, hereCard, thereCard));
            context_.assertSamePlayer(owner);
            if (answer.kind == UiAnswerKind::Keep && answer.card == 1)
            {
                SaveChoice kept;
                kept.keptThere = true;
                kept.version = there;
                kept.bytes = read->bytes;
                return kept;
            }
            try
            {
                SaveChoice saved;
                saved.version = client.saveFile(slot, bytes, there.id);
                return saved;
            }
            catch (const Error& err)
            {
                if (err.code() != "file_conflict" || !err.details()["current"].isObject()) throw;
                seen = FileVersion::fromJson(err.details()["current"]);
            }
        }
    }
    catch (const UiHostClosed&)
    {
        throw Error("file_conflict", "Another device saved this slot first and nobody could be asked which save to keep.", 409);
    }
}

std::vector<ResolvedSave> UiSaves::resolveMergedSaves()
{
    std::lock_guard<std::recursive_mutex> lock(context_.flow());
    Client& client = context_.client();
    std::vector<ResolvedSave> out;
    const auto owner = context_.playerSubject();
    try
    {
        const auto listed = client.listFiles();
        context_.assertSamePlayer(owner);
        for (const SlotView& slot : listed.slots)
        {
            if (!slot.conflict || !slot.file) continue;
            const auto read = client.readFile(slot.key);
            context_.assertSamePlayer(owner);
            const FileVersion& waiting = *slot.conflict;
            const std::string waitingLabel = waiting.platformCloud ? context_.t("conflict.cloud", {{"platform", context_.platformName(*waiting.platformCloud)}}) : context_.t("conflict.merged");
            SaveCard currentCard = card(context_.t("conflict.current"), slot.file->savedAt, slot.file->sizeBytes, slot.key, read ? std::optional<std::string>(read->bytes) : std::nullopt);
            SaveCard waitingCard = card(waitingLabel, waiting.savedAt, waiting.sizeBytes, slot.key, std::nullopt);
            const auto waitingMs = parseTimeMs(waiting.savedAt);
            const auto currentMs = parseTimeMs(slot.file->savedAt);
            const bool waitingNewer = waitingMs && currentMs && *waitingMs > *currentMs;
            currentCard.newer = !waitingNewer;
            waitingCard.newer = waitingNewer;
            const UiAnswer answer = context_.ask(conflictScreen(slot.name.empty() ? slot.key : slot.name, currentCard, waitingCard));
            context_.assertSamePlayer(owner);
            const FileVersion& keep = answer.kind == UiAnswerKind::Keep && answer.card == 1 ? waiting : *slot.file;
            out.push_back({slot.key, client.resolveFile(slot.key, keep.id, slot.file->id)});
        }
    }
    catch (const UiHostClosed&)
    {
        // Nobody could be asked: the slots not resolved yet keep waiting for the next time.
    }
    return out;
}

void UiSaves::resolvePlatformSaveConflict(const PlatformSaveConflict& conflict)
{
    if (!context_.options().platformSaveConflicts) return;
    // The copy belongs to the player it was found for: another player never sees it nor answers it (the copy
    // keeps waiting on the server for its player).
    const auto owner = context_.playerSubject();
    std::lock_guard<std::recursive_mutex> lock(context_.flow());
    Client& client = context_.client();
    try
    {
        if (context_.playerSubject() != owner) return;
        const auto read = client.readFile(conflict.slot);
        if (context_.playerSubject() != owner) return;
        const std::string platform = conflict.platform.platformCloud.value_or(conflict.platform.platform.value_or(""));
        SaveCard serverCard = card(context_.t("conflict.current"), conflict.server.savedAt, conflict.server.sizeBytes, conflict.slot, read ? std::optional<std::string>(read->bytes) : std::nullopt);
        SaveCard platformCard = card(context_.t("conflict.cloud", {{"platform", context_.platformName(platform)}}), conflict.platform.savedAt, conflict.platform.sizeBytes, conflict.slot, conflict.platformData);
        const auto platformMs = parseTimeMs(conflict.platform.savedAt);
        const auto serverMs = parseTimeMs(conflict.server.savedAt);
        const bool platformNewer = platformMs && serverMs && *platformMs > *serverMs;
        serverCard.newer = !platformNewer;
        platformCard.newer = platformNewer;
        const UiAnswer answer = context_.ask(conflictScreen(conflict.slot, serverCard, platformCard));
        if (context_.playerSubject() != owner) return;
        const FileVersion& keep = answer.kind == UiAnswerKind::Keep && answer.card == 1 ? conflict.platform : conflict.server;
        client.resolveFile(conflict.slot, keep.id, conflict.server.id);
    }
    catch (const UiHostClosed&)
    {
        // Nobody could be asked: the copy keeps waiting on the server.
    }
}
}  // namespace krtu::detail
