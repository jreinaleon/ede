// SPDX-License-Identifier: GPL-2.0-or-later
// eCasino: the card images, shared by the casino and the solitaire windows.

#pragma once

#include <FL/Fl_Image.H>
#include <FL/Fl_Shared_Image.H>

#include <array>
#include <cstddef>
#include <string>

namespace ecasino {

inline constexpr int kCardW = 72;
inline constexpr int kCardH = 96;
inline constexpr std::size_t kImageCount = 52;

// What to open after a window closes: the program has one window at a time and the
// buttons "Casino" and "Solitaire" switch between the two games.
enum class Next { quit, casino, solitaire };

// Card images: cards[k] is the file k+1.gif; the deck is shown face down.
struct Images {
    std::array<Fl_Image *, kImageCount> cards{};
    Fl_Image *deck = nullptr;

    bool load(const std::string &dir)
    {
        for (std::size_t k = 0; k < cards.size(); ++k) {
            const std::string path = dir + "/" + std::to_string(k + 1) + ".gif";
            cards[k] = Fl_Shared_Image::get(path.c_str());
            if (cards[k] == nullptr)
                return false;
        }
        deck = Fl_Shared_Image::get((dir + "/deck.gif").c_str());
        return deck != nullptr;
    }
};

// Image index for a card (value * 4 + colour, the ace is 0): the original numbering puts
// the aces first and the other values in reverse order.
inline int image_index(int card)
{
    if (card < 4)
        return card;
    return (13 - card / 4) * 4 + card % 4;
}

} // namespace ecasino
