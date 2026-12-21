// What the announcement window and section decide from their screen, apart from the engine's drawing; no engine types, so it is tested
// without the engine.
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "KrtuworksCore/Types.h"

namespace KrtuworksAnnouncementView
{
	/**
	 * What a screen shows, as text: two reads that are equal need no redraw (the check ticket changes with every read and is not drawn).
	 */
	inline std::string Signature(const krtu::AnnouncementScreen& Screen)
	{
		const char Part = '\x1f';
		std::string Out = Screen.stale() ? "stale" : "fresh";
		for (const krtu::AnnouncementItem& Item : Screen.items())
		{
			Out += '\x1e';
			for (const std::string* Text : {&Item.id, &Item.title, &Item.body, &Item.locale, &Item.startsAt, &Item.endsAt, &Item.inboxUntil})
			{
				Out += *Text;
				Out += Part;
			}
			if (Item.image)
			{
				Out += Item.image->url + Part + std::to_string(Item.image->width) + Part + std::to_string(Item.image->height);
			}
			Out += Part;
			if (Item.button)
			{
				Out += Item.button->label + Part + Item.button->kind + Part + Item.button->target;
			}
			Out += Part;
			if (const auto Live = Screen.button(Item.id))
			{
				Out += Live->label + Part + Live->kind + Part + Live->target;
			}
			Out += Part;
			Out += Item.buttonUntil.value_or("-");
			Out += Part;
			Out += std::to_string(Item.priority) + Part + std::to_string(Item.repeatHours);
			Out += Part;
			Out += Screen.uncertain(Item.id) ? 'u' : 's';
			Out += Item.read ? 'r' : 'n';
			Out += Item.closed ? 'c' : 'o';
			Out += Item.popupEnded ? 'e' : 'l';
		}
		return Out;
	}

	/**
	 * The index of the page on show once the pages changed: the same page while it is still there, else the one now in its place
	 * (never the first for all). `At` is where the page was. `Items` is not empty.
	 */
	inline std::size_t Settle(const std::vector<krtu::AnnouncementItem>& Items, const std::string& Current, std::size_t At)
	{
		const auto Found = std::find_if(Items.begin(), Items.end(), [&Current](const krtu::AnnouncementItem& Item) { return Item.id == Current; });
		if (Found != Items.end())
		{
			return static_cast<std::size_t>(Found - Items.begin());
		}
		return (std::min)(Items.size() - 1, At);
	}
}
