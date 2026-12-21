#include "Files.h"

namespace krtu::detail
{
Files::Files(const Resolved& opts, Api& api, KeyValueStore& store, std::function<std::optional<std::string>()> subject, std::function<int()> generation, std::function<bool(const std::string&)> erased,
             std::function<void()> onSaved)
    : uploads_(opts, store, std::move(erased)),
      reads_(opts, api, uploads_),
      sender_(opts, api, uploads_, reads_, std::move(generation), std::move(onSaved)),
      lane_(uploads_, sender_),
      saves_(uploads_, pacing_, lane_, subject),
      resume_(uploads_, pacing_, saves_, subject),
      offers_(opts, api, reads_)
{
}

SlotList Files::list(const std::optional<std::string>& owner)
{
    return reads_.list(owner);
}

std::optional<FileRead> Files::read(const std::string& slot, const std::optional<SaveDevice>& device, const std::optional<std::string>& ifNoneMatch, const std::optional<std::string>& owner)
{
    return reads_.read(slot, device, ifNoneMatch, owner);
}

FileVersion Files::save(const std::string& slot, const std::string& data, bool conditional, const std::optional<std::string>& baseVersion, const std::optional<SaveDevice>& device,
                        const std::optional<std::string>& owner)
{
    return saves_.save(slot, data, conditional, baseVersion, device, owner);
}

FileVersion Files::saveSettings(const std::string& slot, const std::string& data, const std::optional<SaveDevice>& device)
{
    return saves_.saveSettings(slot, data, device);
}

std::vector<std::string> Files::sendScheduled(bool all)
{
    return saves_.sendScheduled(all);
}

bool Files::scheduledDue()
{
    return pacing_.anyDue();
}

void Files::dropOwner(const std::string& owner)
{
    resume_.dropOwner(owner);
}

std::vector<ResumedUpload> Files::resume()
{
    return resume_.resume();
}

std::vector<WaitingSave> Files::waitingFor(const std::string& owner)
{
    return resume_.waitingFor(owner);
}

FileVersion Files::adoptWaiting(const std::string& uploadId, const std::optional<std::string>& baseVersion)
{
    return resume_.adoptWaiting(uploadId, baseVersion);
}

void Files::discardWaiting(const std::string& uploadId)
{
    resume_.discardWaiting(uploadId);
}

FileVersion Files::offer(const std::string& slot, const std::string& data, const std::string& current, const std::string& sessionId, const std::optional<std::string>& owner)
{
    return offers_.offer(slot, data, current, sessionId, owner);
}

FileVersion Files::resolve(const std::string& slot, const std::string& keep, const std::string& current, const std::optional<std::string>& owner)
{
    return offers_.resolve(slot, keep, current, owner);
}
}  // namespace krtu::detail
