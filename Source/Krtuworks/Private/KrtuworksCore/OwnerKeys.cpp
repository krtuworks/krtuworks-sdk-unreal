#include "OwnerKeys.h"

#include <algorithm>
#include <cstring>

#include "Infrastructure.h"
#include "MobileAdsLedger.h"
#include "OwnerData.h"

namespace krtu::detail
{
namespace ownerkeys
{
namespace
{
constexpr const char* byKey[] = {"announcements:", "bugs:", "bugsFixed:", "cloudAgreed:", "crashes:", "crashesFixed:", "economy:", "economy:pending:", "entitlements:",
                                               "events:", "lbImported:", "levels:", "linkReminder:", "optout:", "presence:", "progress:", "store:pending:"};
constexpr const char* byRecord[] = {"upload:"};

std::optional<std::string> headOfJsonList(const std::string& rest);

/// The families whose key carries the owner inside a JSON text after the prefix, each with the way to read it out.
struct JsonKeyFamily
{
    const char* family;
    std::optional<std::string> (*ownerOf)(const std::string& rest);
};
const JsonKeyFamily jsonKeyFamilies[] = {{uploadOrderFamily, headOfJsonList}};

bool startsWith(const std::string& text, const std::string& start)
{
    return text.compare(0, start.size(), start) == 0;
}

std::optional<std::string> notAnonymous(const std::string& owner)
{
    if (owner.empty() || owner == anonOwner) return std::nullopt;
    return owner;
}

/// The owner at the head of a JSON list in a key (`["owner", ...]`), or nothing for anything else.
std::optional<std::string> headOfJsonList(const std::string& rest)
{
    const auto list = Json::parse(rest);
    if (!list || !list->isArray() || list->items().empty() || !list->items().front().isString()) return std::nullopt;
    return list->items().front().asString();
}

std::optional<std::string> ownerOfRecord(const std::string& clientId, const std::string& key, const std::string& value)
{
    if (!ownedByRecord(clientId, key)) return std::nullopt;
    const std::string marker = "\"owner\":\"";
    const auto at = value.find(marker);
    if (at == std::string::npos) return std::nullopt;
    const auto start = at + marker.size();
    const auto end = value.find('"', start);
    if (end == std::string::npos) return std::nullopt;
    return notAnonymous(value.substr(start, end - start));
}
}  // namespace

bool ownedByRecord(const std::string& clientId, const std::string& key)
{
    const auto prefixes = recordPrefixes(clientId);
    return std::any_of(prefixes.begin(), prefixes.end(), [&key](const std::string& p) { return startsWith(key, p); });
}

std::string clientPrefix(const std::string& clientId)
{
    return "krtu:" + clientId + ":";
}

std::string SharedRecord::keyOf(const std::string& clientId) const
{
    return clientPrefix(clientId) + family;
}

std::string SharedRecord::lockOf(const std::string& clientId) const
{
    return keyOf(clientId) + ":lock";
}

const std::vector<SharedRecord>& sharedRecords()
{
    static const std::vector<SharedRecord> records = {bannerLedgerRecord()};
    return records;
}

void removeFromSharedRecords(KeyValueStore& store, const std::string& clientId, const std::function<bool(const std::string&)>& gone)
{
    eachOf(sharedRecords(), [&](const SharedRecord& record) {
        const auto lock = NamedLocks::take(record.lockOf(clientId), store);
        const auto raw = store.get(record.keyOf(clientId));
        if (!raw) return;
        const auto kept = record.without(*raw, gone);
        if (kept == raw) return;
        if (!kept) store.remove(record.keyOf(clientId));
        else store.set(record.keyOf(clientId), *kept);
    });
}

std::string erasedPrefix(const std::string& clientId)
{
    return clientPrefix(clientId) + "erased:";
}

std::vector<std::string> keyPrefixes(const std::string& clientId)
{
    std::vector<std::string> out;
    for (const char* family : byKey) out.push_back(clientPrefix(clientId) + family);
    return out;
}

std::vector<std::string> recordPrefixes(const std::string& clientId)
{
    std::vector<std::string> out;
    for (const char* family : byRecord) out.push_back(clientPrefix(clientId) + family);
    return out;
}

std::vector<std::string> jsonKeyPrefixes(const std::string& clientId)
{
    std::vector<std::string> out;
    for (const auto& entry : jsonKeyFamilies) out.push_back(clientPrefix(clientId) + entry.family);
    return out;
}

std::optional<std::string> ownerOfKey(const std::string& clientId, const std::string& key)
{
    const auto prefix = clientPrefix(clientId);
    if (!startsWith(key, prefix)) return std::nullopt;
    const auto rest = key.substr(prefix.size());
    const char* longest = nullptr;
    for (const char* family : byKey)
        if (startsWith(rest, family) && (longest == nullptr || std::strlen(family) > std::strlen(longest))) longest = family;
    if (longest != nullptr)
    {
        const auto tail = rest.substr(std::strlen(longest));
        return notAnonymous(tail.substr(0, tail.find(':')));
    }
    for (const auto& entry : jsonKeyFamilies)
        if (startsWith(rest, entry.family))
        {
            const auto owner = entry.ownerOf(rest.substr(std::strlen(entry.family)));
            return owner ? notAnonymous(*owner) : std::nullopt;
        }
    return std::nullopt;
}

std::optional<std::string> ownerOfWrite(const std::string& clientId, const std::string& key, const std::string& value)
{
    if (auto owner = ownerOfKey(clientId, key)) return owner;
    return ownerOfRecord(clientId, key, value);
}
}  // namespace ownerkeys
}  // namespace krtu::detail
