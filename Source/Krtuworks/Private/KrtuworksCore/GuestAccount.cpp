#include "GuestAccount.h"

namespace krtu::detail
{
GuestAccount::GuestAccount(const Resolved& opts, Identity& identity, HttpTransport& http, Clock& clock, SessionKeeper& sessions, std::function<void()> flush)
    : opts_(opts), identity_(identity), http_(http), clock_(clock), sessions_(sessions), flush_(std::move(flush))
{
}

Json GuestAccount::call(const std::string& path, const std::string& purpose, FormFields fields)
{
    fields.emplace_back("client_id", opts_.clientId);
    fields.emplace_back("assertion", identity_.guestProof(purpose));
    const auto answer = wire::send(http_, clock_, wire::form(opts_.idOrigin + path, fields));
    if (answer.status >= 400) throw wire::errorOf(answer);
    return answer.body();
}

std::string GuestAccount::requestDeletion()
{
    quietly(flush_);
    const auto answer = call("/v1/guest/deletion", "delete", {{"confirm", std::string("true")}});
    sessions_.close();
    return answer.getString("deletionDate").value_or("");
}

std::string GuestAccount::cancelDeletion()
{
    return call("/v1/guest/deletion/cancel", "cancel_deletion", {}).getString("status").value_or("");
}

Json GuestAccount::dataExport(bool request)
{
    FormFields fields;
    if (request) fields.emplace_back("request", std::string("true"));
    return call("/v1/guest/data-export", "export_download", fields);
}
}  // namespace krtu::detail
