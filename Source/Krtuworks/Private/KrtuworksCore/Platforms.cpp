#include "KrtuworksCore/Platforms.h"

#include <algorithm>
#include <mutex>

namespace krtu
{
namespace Platforms
{
namespace
{
struct Table
{
    std::mutex gate;
    std::vector<PlatformDescriptor> rows;

    Table()
    {
        PlatformTicket steamTicket;
        steamTicket.grantType = "urn:krtuworks:params:oauth:grant-type:steam-ticket";
        steamTicket.proofField = "steamTicket";
        steamTicket.unavailableCode = "steam_unavailable";
        steamTicket.notConfiguredCode = "steam_not_configured";
        steamTicket.label = "Steam";
        PlatformDescriptor steam;
        steam.name = "STEAM";
        steam.ticket = steamTicket;
        steam.sale = PlatformSale::Overlay;
        steam.licences = true;
        steam.needsServices = true;
        rows.push_back(steam);
        rows.push_back(row("EPIC", PlatformKind::Desktop, PlatformSignIn::Browser, PlatformSale::None));
        rows.push_back(row("XBOX", PlatformKind::Console, PlatformSignIn::DeviceCode, PlatformSale::None));
        rows.push_back(row("PLAYSTATION", PlatformKind::Console, PlatformSignIn::DeviceCode, PlatformSale::None));
        rows.push_back(row("NINTENDO", PlatformKind::Console, PlatformSignIn::DeviceCode, PlatformSale::None));
        rows.push_back(proved(row("IOS", PlatformKind::Phone, PlatformSignIn::App, PlatformSale::Store)));
        rows.push_back(proved(row("ANDROID", PlatformKind::Phone, PlatformSignIn::App, PlatformSale::Store)));
        rows.push_back(row("WEB", PlatformKind::Web, PlatformSignIn::Page, PlatformSale::None));
        rows.push_back(row("WINDOWS", PlatformKind::Desktop, PlatformSignIn::Browser, PlatformSale::None));
        rows.push_back(row("MACOS", PlatformKind::Desktop, PlatformSignIn::Browser, PlatformSale::None));
        rows.push_back(row("LINUX", PlatformKind::Desktop, PlatformSignIn::Browser, PlatformSale::None));
    }

    static PlatformDescriptor proved(PlatformDescriptor made)
    {
        made.deviceProof = true;
        return made;
    }

    static PlatformDescriptor row(const char* name, PlatformKind kind, PlatformSignIn signIn, PlatformSale sale)
    {
        PlatformDescriptor made;
        made.name = name;
        made.kind = kind;
        made.signIn = signIn;
        made.sale = sale;
        return made;
    }
};

Table& table()
{
    static Table instance;
    return instance;
}
}  // namespace

std::function<void()> add(PlatformDescriptor descriptor)
{
    auto& t = table();
    const std::string name = descriptor.name;
    std::lock_guard<std::mutex> lock(t.gate);
    t.rows.erase(std::remove_if(t.rows.begin(), t.rows.end(), [&](const PlatformDescriptor& r) { return r.name == name; }), t.rows.end());
    t.rows.push_back(std::move(descriptor));
    return [name] {
        auto& again = table();
        std::lock_guard<std::mutex> relock(again.gate);
        again.rows.erase(std::remove_if(again.rows.begin(), again.rows.end(), [&](const PlatformDescriptor& r) { return r.name == name; }), again.rows.end());
    };
}

std::optional<PlatformDescriptor> find(const std::string& name)
{
    auto& t = table();
    std::lock_guard<std::mutex> lock(t.gate);
    for (const auto& r : t.rows)
        if (r.name == name) return r;
    return std::nullopt;
}

std::vector<std::string> names()
{
    auto& t = table();
    std::lock_guard<std::mutex> lock(t.gate);
    std::vector<std::string> out;
    for (const auto& r : t.rows) out.push_back(r.name);
    return out;
}

PlatformDescriptor traits(const std::string& name)
{
    if (auto found = find(name)) return *found;
    PlatformDescriptor unknown;
    unknown.name = name;
    return unknown;
}
}  // namespace Platforms
}  // namespace krtu
