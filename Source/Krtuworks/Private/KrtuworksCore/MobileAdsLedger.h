#pragma once

#include <string>

#include "MobileAdsPlumbing.h"
#include "OwnerKeys.h"

namespace krtu::detail
{
/// The account and session a banner was shown under: its impressions are counted for that pair, whoever plays later.
struct AdsBannerScope
{
    std::string owner;
    std::string session;
    /// The network's bridge that shows the banner.
    IAdsFormatsBridge* formats = nullptr;
};

/// The ledger's record as the erasure sees it: it holds the lines of several accounts, and an erased account's lines come out of it under the ledger's own lock.
ownerkeys::SharedRecord bannerLedgerRecord();

/// What banners counted, kept on the device under the account and session that counted it until the server has it.
class AdsLedger : public AdsPlumbing
{
public:
    explicit AdsLedger(const AdsPlumbing& plumbing);

    /// Puts `count` impressions of `placement` on the ledger under `scope`.
    void add(const AdsBannerScope& scope, const std::string& placement, int count);
    /// Sends the ledger's counts of the player who plays now, each under the session that counted it, in reports of at most 1000 with an id of their
    /// own: an answer that was lost is asked again with the same id and the same count, so the server counts it once, and what is over 1000 goes in
    /// the next report. A report nobody answered (no answer, a server error, 408 or 429) stays for the next time; one the server refused is dropped, since it limits nothing.
    void report();

private:
    std::string bannerLedgerKey() const;
    /// One hold at a time on the ledger, in this process and in every process that shares the store: every change reads it and writes it back.
    SharedLock hold();
};
}  // namespace krtu::detail
