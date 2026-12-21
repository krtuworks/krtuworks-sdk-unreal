#pragma once

#include <optional>
#include <string>

#include "KrtuworksCore/Ui.h"
#include "UiContext.h"
#include "UiSignIn.h"

namespace krtu::detail
{
/// The age screen and what is remembered of an answer under 13.
class UiAge
{
public:
    /// What the age screen ended with: a birth date, or the result that ends the flow (the sign-in, under 13).
    struct Outcome
    {
        std::string birthDate;
        std::optional<UiResult> result;
    };

    UiAge(UiContext& context, UiSignIn& signIn) : context_(context), signIn_(signIn) {}

    /// The age screen until it has a real answer: a birth date, the sign-in, or "under 13" (remembered).
    Outcome ask(AgeProblem first);
    /// The age screen is not shown again until the 13th birthday.
    bool underageNow() const;
    /// Until the 13th birthday the age screen is not shown again; at least until tomorrow when the server and this
    /// device's clock disagree.
    void rememberUnderage(const std::string& birthDate);

private:
    UiContext& context_;
    UiSignIn& signIn_;
};
}  // namespace krtu::detail
