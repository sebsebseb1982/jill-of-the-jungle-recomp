#include "game/game.h"

#include <algorithm>
#include <climits>
#include <cstdlib>

namespace jill {
namespace {

constexpr int table(Kind kind) {
    return kKinds[kind].table * 0x100;
}

template <std::size_t N>
int pick(const std::array<int, N>& values, int index) {
    return values[static_cast<std::size_t>(index) % N];
}

} // namespace

const std::array<Game::Handler, kKindCount> Game::kHandlers = {
    &Game::msg_player,     &Game::msg_apple,      &Game::msg_knife,      &Game::msg_null,       &Game::msg_bigant,
    &Game::msg_fly,        &Game::msg_macrotrig,  &Game::msg_demon,      &Game::msg_frog,       &Game::msg_inchworm,
    &Game::msg_zapper,     &Game::msg_bobslug,    &Game::msg_checkpoint, &Game::msg_paul,       &Game::msg_key,
    &Game::msg_pad,        &Game::msg_wiseman,    &Game::msg_fatso,      &Game::msg_fireball,   &Game::msg_cloud,
    &Game::msg_text,       &Game::msg_text,       &Game::msg_frog,       &Game::msg_tiny,       &Game::msg_door,
    &Game::msg_falldoor,   &Game::msg_bridger,    &Game::msg_score,      &Game::msg_token,      &Game::msg_ant,
    &Game::msg_phoenix,    &Game::msg_fire,       &Game::msg_switch,     &Game::msg_gem,        &Game::msg_txtmsg,
    &Game::msg_boulder,    &Game::msg_expl1,      &Game::msg_expl2,      &Game::msg_stalag,     &Game::msg_snake,
    &Game::msg_searock,    &Game::msg_boll,       &Game::msg_mega,       &Game::msg_bat,        &Game::msg_knight,
    &Game::msg_beenest,    &Game::msg_beeswarm,   &Game::msg_crab,       &Game::msg_croc,       &Game::msg_epic,
    &Game::msg_spinblad,   &Game::msg_skull,      &Game::msg_button,     &Game::msg_pac,        &Game::msg_jillfish,
    &Game::msg_jillspider, &Game::msg_jillbird,   &Game::msg_jillfrog,   &Game::msg_bubble,     &Game::msg_jellyfish,
    &Game::msg_badfish,    &Game::msg_elev,       &Game::msg_firebullet, &Game::msg_fishbullet, &Game::msg_eyes,
    &Game::msg_vineclimb,  &Game::msg_flag,       &Game::msg_mapdemo,    &Game::msg_roman,
};

int Game::send(int n, int message, int z) {
    const int kind = obj(n).kind;
    if (kind < 0 || kind >= kKindCount) {
        return 0;
    }
    return (this->*kHandlers[static_cast<std::size_t>(kind)])(n, message, z);
}

// Handlers answer kUpdate with "must be redrawn"; the answers to other messages are not used.

int Game::msg_null(int, int, int) {
    return 0;
}

// ---- Things to collect -------------------------------------------------------------------------

int Game::msg_apple(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kApple) + o.counter / 2, o.x, o.y);
        return 0;
    case kTouch:
        if (o.state > 0) { // a text page disguised as an apple
            if (o.zaphold == 0) {
                sound(6, 0x19);
                text_window(o.state);
            }
            o.zaphold = 4;
            kill_object(n);
        } else if (z == 0) {
            if (pl_.health < 8) {
                ++pl_.health;
            }
            add_score(kKinds[kApple].score, o.x, o.y);
            statmodflg_ |= kDirty;
            sound(2, 0x0B);
            kill_object(n);
            once_message(first_apple_, "APPLES GIVE YOU HEALTH", 2);
        }
        return 1;
    case kUpdate:
        o.counter = (o.counter + (o.xd < 1 ? -1 : 1)) & 7;
        return (o.counter & 1) == 0;
    default:
        return 0;
    }
}

int Game::msg_knife(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kKnife), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            if ((o.statecount < 1 || o.statecount > 10) && count_inventory(kItemKnife) < 3) {
                add_inventory(kItemKnife);
                sound(2, 7);
                kill_object(n);
                once_message(first_knife_, "YOU FOUND A KNIFE!", 2);
            }
        } else if ((kind_of(obj(z)).flags & kKnifeKills) != 0 && o.statecount > 0) {
            o.xd = 0;
            o.yd = 0;
            o.statecount = 15;
            player_kill(z);
            sound(3, 10);
        }
        return 1;
    case kUpdate:
        if (o.statecount < 1) {
            if (o.statecount != -1) {
                return 0;
            }
            if (try_move(n, o.x, o.y + 1) == 0) { // dropped: slide down to the floor
                o.statecount = 0;
            }
            return 1;
        }
        ++o.statecount;
        if (o.statecount > 14) { // comes back to the player
            Word dx;
            Word dy;
            seek_player(n, dx, dy);
            o.xd = std::clamp(o.xd + dx, -8, 8);
            o.yd = std::clamp(o.yd + dy, -4, 4);
        }
        if (try_move(n, o.x + o.xd, o.y + o.yd) == 0 || o.statecount > 0x40) {
            o.statecount = -1;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_key(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(0xE06 + o.counter / 2, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            add_inventory(kItemKey);
            sound(3, 6);
            kill_object(n);
            once_message(first_key_, "YOU FOUND A KEY!", 2);
        }
        return 1;
    case kUpdate:
        o.counter = (o.counter + 1) & 7;
        return (o.counter & 1) == 0;
    default:
        return 0;
    }
}

int Game::msg_gem(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kGem) + o.counter / 2 + 4, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            once_message(first_gem_, "USE GEMS TO OPEN DOORS ON THE MAP", 2);
            add_inventory(kItemGem);
            sound(3, 0x10);
            add_score(kKinds[kGem].score, o.x, o.y);
            kill_object(n);
        }
        return 1;
    case kUpdate:
        o.counter = (o.counter + 1) & 7;
        return (o.counter & 1) == 0;
    default:
        return 0;
    }
}

int Game::msg_token(int n, int message, int z) {
    Object& o = obj(n);
    if (o.counter < 0 || o.counter >= kItemCount) {
        return 0;
    }
    const std::size_t item = static_cast<std::size_t>(static_cast<int>(o.counter));
    switch (message) {
    case kDraw:
        draw(0xE00 + episode_.exe().word("_inv_shape", item), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            if (episode_.exe().word("_inv_xfm", item) != 0) {
                transform(o.counter);
            } else {
                if (inv_first_[item] != 0) {
                    --inv_first_[item];
                    bottom_message(episode_.exe().far_text("_inv_getmsg", item), 7);
                }
                sound(3, 0x19);
                if (o.counter != kItemBag || count_inventory(kItemBag) == 0) {
                    add_inventory(o.counter);
                    kill_object(n);
                }
            }
            statmodflg_ |= kDirty;
        } else if (obj(z).kind == kRoman || obj(z).kind == kDemon) { // the guard takes its bribe
            kill_object(n);
            obj(z).info1 = 1;
        }
        return 1;
    case kUpdate:
        if (o.counter != kItemBag) {
            return 0;
        }
        try_move(n, o.x, o.y + 1);
        return 1;
    default:
        return 0;
    }
}

int Game::msg_flag(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kFlag) + o.counter / 2 + 1, o.x + 2, o.y);
        return 0;
    case kTouch:
        if (z == 0 && o.state == 0) {
            o.state = 1;
            add_score(6, o.x, o.y);
            sound(2, 0x20);
            explode1(o.x, o.y, 5);
        }
        return 1;
    case kUpdate:
        ++o.counter;
        if (o.counter > 5) {
            o.counter = 0;
        }
        return (o.counter & 1) == 0;
    default:
        return 0;
    }
}

int Game::msg_epic(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kEpic) + (gamecount_ & 7), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            add_score(25, o.x, o.y);
            ++o.state;
            if (o.state < 11) {
                sound(2, 0x20);
            } else {
                explode1(o.x, o.y, 10);
                kill_object(n);
                sound(3, 0x30);
            }
        }
        return 1;
    case kUpdate:
        return 1;
    default:
        return 0;
    }
}

// ---- Walking enemies ---------------------------------------------------------------------------

int Game::msg_bigant(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw: {
        int shape = table(kBigAnt);
        if (o.state == 0) {
            shape += (o.xd > 0 ? 10 : 0) + o.counter;
        } else {
            shape += o.xd < 0 ? o.state + 4 : 10 - o.state;
        }
        draw(shape, o.x, o.y);
        return 0;
    }
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        if (o.state != 0) {
            --o.state;
            return 1;
        }
        ++o.counter;
        if (o.counter > 4) {
            o.counter = 0;
        }
        if (!crawl(n, o.xd, 0)) {
            o.state = 5;
            o.xd = -o.xd;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_ant(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw: {
        int shape = table(kAnt);
        if (o.state == 0) {
            shape += (o.xd < 0 ? 5 : 0) + o.counter;
        } else {
            shape += o.xd < 0 ? 14 - o.state * 5 : o.state * 5 - 1;
        }
        draw(shape, o.x, o.y);
        return 0;
    }
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        if (o.state != 0) {
            --o.state;
            return 1;
        }
        ++o.counter;
        if (o.counter > 3) {
            o.counter = 0;
        }
        if (!crawl(n, o.xd, 0)) {
            o.state = 2;
            o.xd = -o.xd;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_inchworm(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kInchworm) + (o.xd < 0 ? 3 : 0) + o.statecount, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        o.counter = (o.counter + 1) & 3;
        if (o.counter != 0) {
            return 0;
        }
        o.statecount ^= 1;
        if (!crawl(n, o.xd, 0)) {
            o.xd = -o.xd;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_bobslug(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kBobSlug) + (o.xd < 1 ? 6 - o.state : static_cast<int>(o.state)), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        if (o.state == 0) {
            if (!crawl(n, o.xd, 0)) {
                o.state = 1;
            }
            return 1;
        }
        o.statecount ^= 1;
        if ((o.statecount & 1) != 0) {
            return 0;
        }
        ++o.state;
        if (o.state > 5) {
            o.state = 0;
            o.xd = -o.xd;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_fatso(int n, int message, int z) {
    static constexpr std::array<int, 4> kStep = {0, 1, 2, 1};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kFatso) + (o.xd > 0 ? 3 : 0) + pick(kStep, o.counter / 4), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        ++o.counter;
        if (o.counter > 15) {
            o.counter = 0;
        }
        if ((o.counter & 1) != 0) {
            return 0;
        }
        if (random() % 30 == 0) {
            seek_player(n, o.xd, o.yd);
            o.yd = 0;
            o.xd = o.xd * 4;
        }
        if (crawl(n, o.xd, 0)) {
            sound(1, 0x11);
        } else {
            o.xd = -o.xd;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_roman(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kRoman) + (o.xd > 0 ? 8 : 0) + o.counter, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0 && o.info1 == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        o.counter = (o.counter + 1) & 7;
        if (random() % 30 == 0) {
            Word dx;
            Word dy;
            seek_player(n, dx, dy);
            o.yd = 0;
            o.xd = std::abs(o.xd) * dx;
        }
        if (crawl(n, o.xd, 0)) {
            sound(1, 0x11);
        } else {
            o.xd = -o.xd;
        }
        return 1;
    default:
        return 0;
    }
}

// Shared by the frog and the bunny.
int Game::msg_frog(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw: {
        int shape = kind_of(o).table * 0x100 + (o.xd < 0 ? 3 : 0);
        if (o.state == 1) {
            shape += o.yd > 0 ? 2 : 1;
        }
        draw(shape, o.x, o.y);
        return 0;
    }
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate: {
        Word dx;
        Word dy;
        if (o.state == 0) {
            ++o.counter;
            if (o.counter <= 16) {
                return 0;
            }
            o.state = 1;
            seek_player(n, dx, dy);
            o.xd = dx * 4;
            o.yd = -10;
            return 1;
        }
        ++o.yd;
        if (o.yd > 12) {
            o.yd = 10;
        }
        const int x = o.x + o.xd;
        const int y = o.y + o.yd;
        if ((try_move(n, x, y) & 3) == 0) {
            if (o.yd < 0) {
                o.yd = 0;
            } else {
                try_move(n, x, align16(y) + 16 - o.yl);
                seek_player(n, dx, dy);
                o.xd = dx;
                o.state = 0;
                o.counter = 0;
                sound(1, 0x12);
            }
        }
        return 1;
    }
    default:
        return 0;
    }
}

int Game::msg_snake(int n, int message, int z) {
    static constexpr std::array<int, 4> kHead = {0, 1, 0, 2};
    static constexpr std::array<int, 4> kBody = {3, 5, 4, 6};
    static constexpr std::array<int, 4> kTail = {7, 7, 8, 8};
    Object& o = obj(n);
    const int shape = table(kSnake);
    switch (message) {
    case kDraw: {
        const bool left = o.xd < 1;
        draw(pick(kHead, o.counter) + shape + (left ? 9 : 0), left ? static_cast<int>(o.x) : o.x + o.xl - 16, o.y);
        for (int i = 1; i <= (o.xl - 24) / 8; ++i) {
            draw(pick(kBody, o.counter) + shape, o.x + (left ? i + 1 : i) * 8, o.y + 12);
        }
        draw(pick(kTail, o.counter) + shape + (left ? 5 : 0), left ? o.x + o.xl - 8 : static_cast<int>(o.x), o.y + 12);
        return 0;
    }
    case kTouch:
        if (z == 0) {
            hit_player(n);
        } else if ((kind_of(obj(z)).flags & kWeapon) != 0 && o.state == 0) { // loses one segment per hit
            note_modified(n);
            o.state = 16;
            o.xl -= 8;
            if (o.xl < 24) {
                player_kill(n);
            } else {
                sound(3, 0x1F);
            }
        }
        return 1;
    case kUpdate:
        if (o.state > 0) {
            --o.state;
        }
        o.counter = (o.counter + 1) & 3;
        if (!crawl(n, o.xd, 0)) {
            o.xd = -o.xd;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_croc(int n, int message, int z) {
    Object& o = obj(n);
    const int shape = table(kCroc);
    switch (message) {
    case kDraw: {
        const bool left = o.xd < 1;
        const int step = o.counter & 3;
        draw(shape + step + 4 + (left ? 8 : 0), left ? static_cast<int>(o.x) : o.x + 32, o.y);
        draw(shape + step + (left ? 8 : 0), left ? o.x + 32 : static_cast<int>(o.x), o.y);
        return 0;
    }
    case kTouch:
        if (z == 0) {
            hit_player(n);
        } else if ((cell_info(static_cast<int>(obj(z).kind) & 0xFF).flags & 0x4000) != 0 && o.state == 0) {
            // The original looks the kind up in the cell table, not in the kind table.
            note_modified(n);
            o.state = 16;
            Word dx;
            Word dy;
            seek_player(n, dx, dy);
            if (o.xd * dx < 1) {
                player_kill(n);
            } else {
                o.xd = -o.xd;
            }
        }
        return 1;
    case kUpdate:
        if (o.state > 0) {
            --o.state;
        }
        o.counter = (o.counter + 1) & 3;
        if (!crawl(n, o.xd, 0)) {
            o.xd = -o.xd;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_crab(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(o.counter + table(kCrab), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        o.counter = (o.counter + 1) & 3;
        if (o.state == 0) { // on the floor
            if (o.xd == 0) {
                o.xd = (random() % 2) * 8 - 4;
            }
            if ((o.x & 15) == 0 && can_do(n, o.x, o.y, 4) == 0 && random() % 2 == 0) {
                o.state = 1;
            }
            if (o.state == 0 && !crawl(n, o.xd, 0)) {
                o.xd = -o.xd;
            }
        }
        if (o.state == 1) { // on a vine
            if (o.yd == 0) {
                o.yd = (random() % 2) * 4 - 2;
            }
            if (!just_move(n, o.x, o.y + o.yd)) {
                o.yd = -o.yd;
                just_move(n, o.x, o.y + o.yd);
            }
            if ((o.y & 15) == 0) {
                if (crawl(n, o.xd, 0)) {
                    o.state = 0;
                } else if (crawl(n, -o.xd, 0)) {
                    o.state = 0;
                    o.xd = -o.xd;
                }
            }
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_wiseman(int n, int message, int z) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kWiseman) + (o.xd > 0 ? 5 : 0) + o.state, o.x, o.y);
        return 0;
    }
    if (message != kTouch && message != kUpdate) {
        return 0;
    }
    if (message == kUpdate) {
        if (o.counter == 0) {
            o.state = (o.state + 1) & 3;
            o.counter = 1;
            if (!crawl(n, o.xd, 0)) {
                o.xd = -o.xd;
            }
            return 1;
        }
        --o.counter;
    }
    if (z == 0) {
        // The original reads and marks the other object instead of the wise man.
        if (o.zaphold == 0) {
            bottom_message(obj(z).inside, 7);
        }
        obj(z).zaphold = 3;
        return 0;
    }
    return 1;
}

// ---- Flying enemies ----------------------------------------------------------------------------

int Game::msg_fly(int n, int message, int z) {
    static constexpr std::array<int, 4> kWing = {0, 1, 2, 1};
    static constexpr std::array<int, 8> kWave = {1, 2, 1, 0, -1, -2, -1, 0};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(pick(kWing, o.counter & 3) + table(kFly) + (o.xd < 1 ? 0 : 4), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            explode1(o.x, o.y, 4);
            ouch(1, kHurt);
            kill_object(n);
        }
        return 1;
    case kUpdate:
        if (!just_move(n, o.x + o.xd, pick(kWave, o.counter) + o.y)) {
            o.xd = -o.xd;
            sound(1, 0x0F);
        }
        o.counter = (o.counter + 1) & 7;
        return 1;
    default:
        return 0;
    }
}

int Game::msg_phoenix(int n, int message, int z) {
    static constexpr std::array<int, 8> kWing = {0, 1, 2, 3, 2, 1, 9, 9};
    static constexpr std::array<int, 8> kLeft = {4, 4, 4, 4, 4, 4, -1, -1};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(pick(kWing, o.counter) + table(kPhoenix) + (o.xd < 0 ? pick(kLeft, o.counter) : 0), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            explode1(o.x, o.y, 4);
            ouch(1, kHurt);
            explode2(0);
            kill_object(n);
        }
        return 1;
    case kUpdate: {
        if (can_do(n, o.x, o.y, 1) == 0) {
            return 0;
        }
        const int x = o.x + o.xd;
        const int y = o.y;
        ++o.counter;
        if (o.counter == 6 || o.counter > 7) {
            o.counter = 0;
        }
        if (!just_move(n, x, y)) {
            o.xd = -o.xd;
            sound(1, 0x0F);
        } else if (can_do(n, o.x + o.xd, y, 1) == 0) {
            o.counter = 6;
        }
        return 1;
    }
    default:
        return 0;
    }
}

int Game::msg_demon(int n, int message, int z) {
    static constexpr std::array<int, 6> kWing = {0, 1, 2, 3, 2, 1};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(pick(kWing, o.counter / 2) + table(kDemon) + (o.xd < 0 ? 4 : 0), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0 && o.info1 == 0) {
            hit_player(n);
        } else if (obj(z).kind == kSpinBlade) {
            if (o.state == 0) {
                ++o.statecount;
                if (o.statecount < 6) {
                    explode1(o.x, o.y, 4);
                } else {
                    explode2(n);
                    kill_object(n);
                }
            }
            o.state = 4;
        }
        return 1;
    case kUpdate: {
        ++o.counter;
        if (o.counter > 11) {
            o.counter = 0;
        }
        const bool moved = just_move(n, o.x + o.xd, o.y + o.yd);
        if ((!moved || random() % 36 == 0) && o.info1 == 0) {
            point_vector(0, n, o.xd, o.yd, 4);
            add_object(kFireball, o.x, o.y);
            last_object().xd = o.xd;
            last_object().yd = o.yd;
            if (random() % 2 == 0) {
                o.xd = random() % 5 - 2;
                o.yd = random() % 5 - 2;
            } else {
                o.xd = o.xd / 2;
                o.yd = o.yd / 2;
            }
        }
        o.state -= o.state > 0;
        return 1;
    }
    default:
        return 0;
    }
}

int Game::msg_bat(int n, int message, int z) {
    static constexpr std::array<int, 4> kOffset = {0, 8, 0, 8};
    static constexpr std::array<int, 4> kWing = {1, 2, 3, 2};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        if (o.state == 0) {
            draw(table(kBat), o.x + 6, o.y + 2);
        } else {
            draw(table(kBat) + pick(kWing, o.counter / 2) + (o.xd < 0 ? 3 : 0), o.x, o.y + pick(kOffset, o.counter / 2));
        }
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        o.counter = (o.counter + 1) & 7;
        if (o.state == 0) { // asleep
            if (random() % 40 != 0) {
                return 0;
            }
            o.state = 1;
            o.xd = (random() % 2) * 8 - 4;
            o.yd = 2;
            return 1;
        }
        switch (try_move(n, o.x + o.xd, o.y + o.yd)) {
        case 1:
            if (random() % 35 == 0) {
                o.xd = -o.xd;
            }
            if (random() % 20 == 0) {
                o.yd = -o.yd;
            }
            break;
        case 2:
            o.xd = -o.xd;
            break;
        default:
            o.xd = -o.xd;
            if (random() % 3 == 0 && o.yd < 0) {
                o.state = 0;
                try_move(n, o.x, align16(o.y));
            } else {
                o.yd = -o.yd;
            }
            break;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_beenest(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw: {
        int shape = table(kBeeNest);
        if (o.counter == 1) {
            shape += 1;
        } else if (o.counter == 2) {
            shape += o.xd < 1 ? 2 : 3;
        }
        draw(shape, o.x, o.y);
        return 0;
    }
    case kTouch:
        if ((kind_of(obj(z)).flags & kWeapon) != 0) {
            add_score(kKinds[kBeeNest].score, o.x, o.y);
            explode1(o.x, o.y, 10);
            kill_object(n);
            sound(3, 0x20);
        }
        return 1;
    case kUpdate:
        if ((gamecount_ & 3) == 2) {
            if (o.counter == 0) {
                if (random() % 32 != 0) {
                    return 0;
                }
                o.counter = 1;
                seek_player(n, o.xd, o.yd);
            } else {
                ++o.counter;
                if (o.counter > 2) {
                    o.counter = 0;
                    add_object(kBeeSwarm, o.x + o.xd * 8, o.y);
                }
            }
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_beeswarm(int n, int message, int z) {
    static constexpr std::array<int, 32> kSpeed = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
                                                   3, 3, 3, 3, 3, 2, 2, 2, 2, 1, 1, 1, 1, 0, 0, 0};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kBeeSwarm) + o.counter + (o.xd < 1 ? 0 : 3) + 4, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        ++o.state;
        if (o.state > 160) {
            kill_object(n);
            return 1;
        }
        ++o.counter;
        if (o.counter > 2) {
            o.counter = 0;
        }
        seek_player(n, o.xd, o.yd);
        o.xd = (random() % 2 + o.xd * 2) * pick(kSpeed, o.state & 31) / 2;
        o.yd = (random() % 2 + o.yd * 2) * pick(kSpeed, (o.state + 16) & 31) / 2;
        just_move(n, o.x + o.xd, o.y + o.yd);
        return 1;
    default:
        return 0;
    }
}

// Bouncing balls that follow the next bigger one.
int Game::msg_boll(int n, int message, int z) {
    static constexpr std::array<int, 6> kSize = {4, 6, 8, 10, 12, 14};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kBoll) + o.counter, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate: {
        Word dx = o.xd;
        Word dy = 1;
        o.xl = pick(kSize, o.counter);
        o.yl = pick(kSize, o.counter);
        int leader = -1;
        int nearest = 0x60;
        for (int i = 0; i < numscrnobjs_; ++i) {
            const int m = scrnobjs_[static_cast<std::size_t>(i)];
            if (obj(m).kind == kBoll && o.counter < obj(m).counter && vector_distance(n, m) < nearest) {
                leader = m;
                nearest = vector_distance(n, m);
            }
        }
        if (leader >= 0) {
            point_vector(leader, n, dx, dy, 4);
        }
        o.xd = std::clamp(o.xd + dx, -12, 12);
        o.yd = std::clamp(o.yd + dy, -12, 12);
        if (!just_move(n, o.x + o.xd, o.y)) {
            o.xd = -o.xd;
        }
        if (!just_move(n, o.x, o.y + o.yd) && !just_move(n, o.x, align16(o.y + o.yd) + 16 - o.yl)) {
            o.yd = -o.yd;
            sound(1, 9);
        }
        return 1;
    }
    default:
        return 0;
    }
}

// ---- Water -------------------------------------------------------------------------------------

int Game::msg_bubble(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kBubble) + o.counter + 6, o.x, o.y);
    } else if (message == kUpdate) {
        if (random() % 15 == 0) {
            ++o.counter;
        }
        if (o.counter > 2 || !on_screen(n)) {
            kill_object(n);
        } else {
            const int y = o.y - o.counter - 1;
            if (!fish_do(n, random() % 3 + o.x - 1, y)) {
                kill_object(n);
            }
        }
        return 1;
    }
    return 0;
}

int Game::msg_jellyfish(int n, int message, int z) {
    static constexpr std::array<int, 10> kFrame = {9, 10, 11, 12, 13, 14, 13, 12, 11, 10};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(pick(kFrame, o.counter) + table(kJellyfish), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        } else if ((kind_of(obj(z)).flags & kWeapon) != 0) {
            explode1(o.x, o.y, 20);
            kill_object(n);
        }
        return 1;
    case kUpdate:
        ++o.counter;
        if (o.counter > 9) {
            o.counter = 0;
        }
        o.xd += (random() % 3 - 1) * (std::abs(o.xd) < 3 ? 2 : 1);
        o.xd = std::clamp<int>(o.xd, -6, 6);
        o.yd += (random() % 3 - 1) * (o.yd < 2 ? 2 : 1);
        o.yd = std::clamp<int>(o.yd, -6, 6);
        if (!fish_do(n, o.x + o.xd, o.y)) {
            o.xd = -o.xd;
        }
        if (!fish_do(n, o.x, o.y + o.yd)) {
            o.yd = -o.yd;
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_badfish(int n, int message, int z) {
    static constexpr std::array<int, 4> kFrame = {0, 1, 2, 1};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(pick(kFrame, o.counter & 3) + table(kBadFish) + (o.xd > 0 ? 3 : 0) + 15, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        } else if ((kind_of(obj(z)).flags & kWeapon) != 0) {
            player_kill(n);
        }
        return 1;
    case kUpdate:
        ++o.counter;
        if (random() % 20 == 0) {
            o.xd = (random() % 3) * 4 - 4;
            o.yd = o.xd == 0 ? (random() % 2) * 4 - 2 : (random() % 3) * 2 - 2;
        }
        if (!fish_do(n, o.x + o.xd, o.y)) {
            o.xd = -o.xd;
        }
        if (!fish_do(n, o.x, o.y + o.yd)) {
            o.yd = -o.yd;
        }
        if (random() % 4 == 0) {
            add_object(kBubble, o.x + 6, o.y - 2);
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_searock(int n, int message, int) {
    const Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kSearock) + 0x22, o.x, o.y);
    } else if (message == kUpdate && random() % 12 == 0) {
        add_object(kBubble, o.x + 2, o.y + 4);
        return 1;
    }
    return 0;
}

// ---- Projectiles and effects -------------------------------------------------------------------

int Game::msg_spinblad(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kSpinBlade) + o.counter, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0 && o.substate > 7) { // caught
            kill_object(n);
        } else if ((kind_of(obj(z)).flags & kBladeKills) != 0) {
            kill_object(n);
            player_kill(z);
            sound(3, 10);
        }
        return 1;
    case kUpdate: {
        o.counter = (sign(o.xd) + o.counter) & 3;
        ++o.substate;
        if (o.substate > 0x3F || !on_screen(n)) {
            kill_object(n);
            return 1;
        }
        int target = -1;
        int nearest = 0x7FFF;
        for (int i = 0; i < numscrnobjs_; ++i) {
            const int m = scrnobjs_[static_cast<std::size_t>(i)];
            if ((kind_of(obj(m)).flags & kBladeKills) != 0 && m != 0) {
                const int distance = vector_distance(n, m);
                if (distance < nearest && distance < 0x60) {
                    target = m;
                    nearest = distance;
                }
            }
        }
        Word dx;
        Word dy;
        if (target >= 0) {
            point_vector(target, n, dx, dy, 3);
        }
        o.xd = std::clamp(o.xd + dx, -12, 12);
        o.yd = std::clamp(o.yd + 1, -12, 12); // always falls, whatever the aim
        o.substate += try_break_wall(n, o.x + o.xd, o.y + o.yd) * 10;
        if (!just_move(n, o.x + o.xd, o.y)) {
            o.xd = -o.xd;
        }
        const int floor = align16(o.y + o.yd) + 16 - kKinds[kSpinBlade].yl;
        if (!just_move(n, o.x, o.y + o.yd)) {
            sound(1, 0x23);
            if (o.y == floor || !just_move(n, o.x, floor)) {
                o.yd = -o.yd;
            }
        }
        if (!just_move(n, o.x, o.y)) {
            kill_object(n);
        }
        return 1;
    }
    default:
        return 0;
    }
}

int Game::msg_fireball(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kFireball) + o.counter / 2, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
            explode2(0);
        }
        return 1;
    case kUpdate:
        if (!on_screen(n)) {
            kill_object(n);
            return 1;
        }
        ++o.counter;
        if (o.counter > 7) {
            o.counter = 0;
        }
        if (!just_move(n, o.x + o.xd, o.y + o.yd)) {
            kill_object(n);
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_firebullet(int n, int message, int z) {
    static constexpr std::array<int, 20> kWave = {3, 2, 1, 1, 0, -1, -1, -2, -2, -3, -3, -2, -2, -1, -1, 0, 1, 1, 2, 3};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kFireBullet) + o.counter, o.x, o.y);
        return 0;
    case kTouch:
        if ((kind_of(obj(z)).flags & kKnifeKills) != 0) {
            kill_object(n);
            player_kill(z);
            sound(3, 10);
        }
        return 1;
    case kUpdate:
        if (!on_screen(n)) {
            kill_object(n);
            return 1;
        }
        o.counter = (o.counter + 1) & 3;
        ++o.state;
        if (o.state > 19) {
            o.state = 0;
        }
        try_break_wall(n, o.x + o.xd, o.y + o.yd);
        just_move(n, o.x, pick(kWave, o.state) + o.y + o.yd);
        if (!just_move(n, o.x + o.xd, o.y)) {
            kill_object(n);
        } else {
            ++o.substate;
            if (o.substate > 0x4F) {
                kill_object(n);
            }
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_fishbullet(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kFishBullet) + (o.xd > 0) + 0x15, o.x, o.y);
    } else if (message == kUpdate) {
        if (!on_screen(n)) {
            kill_object(n);
            return 0;
        }
        if (!just_move(n, o.x + o.xd, o.y)) {
            kill_object(n);
        }
        return 1;
    }
    return 0;
}

int Game::msg_expl1(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kExplosion1) + o.state + 12 - o.counter / 8 * 3, o.x, o.y);
    } else if (message == kUpdate) {
        ++o.counter;
        if (o.counter < 40 && on_screen(n)) {
            ++o.yd;
            if (o.yd > 12) {
                o.yd = 12;
            }
            move_object(n, o.x + o.xd, o.y + o.yd);
        } else {
            kill_object(n);
        }
        return 1;
    }
    return 0;
}

int Game::msg_expl2(int n, int message, int) {
    static constexpr std::array<int, 9> kFrame = {32, 31, 30, 29, 28, 29, 30, 31, 32};
    Object& o = obj(n);
    if (message == kDraw) {
        draw(pick(kFrame, o.counter) + table(kExplosion2), o.x, o.y);
    } else if (message == kUpdate) {
        ++o.counter;
        if (o.counter > 8 || !on_screen(n)) {
            kill_object(n);
        }
        return 1;
    }
    return 0;
}

int Game::msg_score(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        screen_.font_color(gamevp_, (o.counter & 3) + 1, -1);
        const std::string digits = std::to_string(static_cast<int>(o.state));
        for (std::size_t i = 0; i < digits.size(); ++i) {
            draw(digits[i] + 0x3D0, o.x + static_cast<int>(i) * 4, o.y);
        }
    } else if (message == kUpdate) {
        --o.counter;
        if (o.counter < 0 || !on_screen(n)) {
            kill_object(n);
        } else {
            o.x += o.xd;
            o.y += o.yd;
            --o.yd;
        }
        return 1;
    }
    return 0;
}

// ---- Hazards and scenery -----------------------------------------------------------------------

int Game::msg_zapper(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kZapper) + o.counter + 0x4000, o.x, o.y);
    } else if (message == kTouch) {
        ouch(16, kBurn);
    } else if (message == kUpdate) {
        ++o.counter;
        if (o.counter > 4) {
            o.counter = 0;
        }
        return 1;
    }
    return 0;
}

int Game::msg_fire(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kFire) + o.counter / 2 + (o.yd > 0 ? 6 : 0), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0 && o.state != 1) {
            ouch(2, kHurt);
            explode2(0);
            o.state = 1;
        }
        return 1;
    case kUpdate:
        ++o.counter;
        if (o.counter > 11 || o.counter < 0) {
            kill_object(n);
        }
        return (o.counter & 1) == 0;
    default:
        return 0;
    }
}

int Game::msg_boulder(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(o.counter + 0xE18, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        }
        return 1;
    case kUpdate:
        if (can_do(n, o.x, o.y + 1, 3) == 3) { // falling
            o.yd += 2;
            if (o.yd > 12) {
                o.yd = 12;
            }
            if (try_move(n, o.x + o.xd, o.y + o.yd) != 1) {
                try_move(n, o.x, align16(o.y + o.yd - 1) + 16 - kKinds[kBoulder].yl);
                o.xd = 0;
            }
        } else {
            if (o.yd != 0) {
                sound(2, 0x2D);
            }
            o.yd = 0;
            if (o.xd == 0) {
                seek_player(n, o.xd, o.yd);
                o.xd = o.xd * 4;
            }
            o.counter = (o.counter + (o.xd < 1 ? -1 : 1)) & 3;
            o.yd = 0;
            if (try_move(n, o.x + o.xd, o.y) != 1) {
                o.xd = -o.xd;
            }
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_stalag(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(0xE21, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            ouch(2, kBurn);
        }
        return 1;
    case kUpdate:
        if (o.yd == 0) {
            return 0;
        }
        if (!try_move_y(n, o.x, o.y + o.yd)) {
            sound(2, 0x1B);
            kill_object(n);
        }
        o.yd += 2;
        if (o.yd > 16) {
            o.yd = 16;
        }
        return 1;
    case kTrigger:
    case kTriggerOn:
        if (o.yd == 0) {
            o.yd = 2;
            sound(3, 0x2F);
        }
        kill_object(z); // the pad works once
        return 1;
    default:
        return 0;
    }
}

int Game::msg_mega(int n, int message, int) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kMega) + o.xd, o.x, o.y);
        return 0;
    case kUpdate:
        if (o.state == 0) {
            return 0;
        }
        o.yd += 2;
        if (o.yd > 16) {
            o.yd = 16;
        }
        if (!just_move(n, o.x, o.y + o.yd)) {
            o.yd = 2 - o.yd;
            if (o.yd == 0) {
                return 0;
            }
            sound(2, 0x1C);
        }
        return 1;
    case kTrigger:
        o.state = 1;
        return 1;
    default:
        return 0;
    }
}

int Game::msg_knight(int n, int message, int z) {
    static constexpr std::array<int, 11> kOffset = {8, 8, 0, 0, 0, 0, 0, 0, 0, 0, 8};
    static constexpr std::array<int, 11> kFrame = {0, 0, 1, 2, 3, 4, 4, 3, 2, 1, 0};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(pick(kFrame, o.statecount) + table(kKnight), pick(kOffset, o.statecount) + o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0 && o.state == 1) {
            bottom_message(episode_.exe().text("_xknightmsg"), 7);
            ouch(16, kBurn);
        } else if ((kind_of(obj(z)).flags & kWeapon) != 0) {
            once_message(first_knight_, "YOUR FEEBLE ATTEMPT FAILS.", 2);
        }
        return 1;
    case kUpdate:
        o.state = o.statecount == 6;
        if ((gamecount_ & 1) == 0 || o.statecount == o.xd) {
            return 0;
        }
        ++o.statecount;
        if (o.statecount > 9) {
            o.statecount = 0;
            o.xd = 0;
        }
        return 1;
    case kTrigger:
        o.xd = 10;
        return 1;
    case kTriggerOn:
        o.xd = 6;
        return 1;
    case kTriggerOff:
        o.xd = 0;
        return 1;
    default:
        return 0;
    }
}

int Game::msg_skull(int n, int message, int) {
    static constexpr std::array<int, 8> kEyes = {3, 4, 5, 6, 7, 6, 5, 4};
    static constexpr std::array<int, 4> kFace = {0, 1, 2, 1};
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(pick(kFace, (o.statecount / 2) & 3) + table(kSkull), o.x, o.y);
        if (o.state != 0) {
            draw(pick(kEyes, o.statecount) + table(kSkull), o.x, o.y + 5);
            draw(pick(kEyes, (o.statecount + 4) & 7) + table(kSkull), o.x + 10, o.y + 6);
        }
        return 0;
    case kUpdate:
        if (o.state == 0) {
            return 0;
        }
        o.statecount = (o.statecount + 1) & 7;
        return 1;
    case kTrigger:
        if (o.state == 0) {
            o.state = 1;
            o.statecount = 0;
            sound(4, 0x21);
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_eyes(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kEye), o.x, o.y);
        draw(table(kEye) + 1, o.x + o.xd + 5, o.y + o.yd + 4);
    } else if (message == kUpdate) {
        Word dx;
        Word dy;
        point_vector(0, n, dx, dy, 3);
        dy = dy >= 1 ? 1 : -1;
        if (dx < -2) {
            dx = -2;
        }
        if (o.xd == dx && o.yd == dy) {
            return 0;
        }
        o.xd = dx;
        o.yd = dy;
        return 1;
    }
    return 0;
}

int Game::msg_vineclimb(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kVineClimb) + o.counter / 2, o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            Object& player = obj(0);
            if (!state_has(player.state, 2)) { // knocks the player off the vine
                if (!just_move(0, player.x - 8, player.y)) {
                    just_move(0, player.x + 8, player.y);
                }
                player.state = kStand;
                player.substate = 0;
            }
            hit_player(n);
        }
        return 1;
    case kUpdate:
        o.counter = (o.counter + 1) & 7;
        if (o.yd == 0) {
            o.yd = 2;
        }
        if (object_do(n, o.x, o.y + o.yd, 4) == 0) {
            move_object(n, o.x, o.y + o.yd);
        } else {
            o.yd = -o.yd;
        }
        return 1;
    default:
        return 0;
    }
}

// Follows a corridor made of one kind of cell.
int Game::msg_pac(int n, int message, int z) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(table(kPac) + (o.xd < 0 ? 1 : o.yd > 0 ? 3 : o.yd < 0 ? 2 : 0), o.x, o.y);
        return 0;
    case kTouch:
        if (z == 0) {
            hit_player(n);
        } else if (obj(z).kind == kFireBullet) {
            kill_object(n);
        }
        return 1;
    case kUpdate:
        if ((o.x & 15) == 0 && (o.y & 15) == 0) {
            const int x = o.x / 16;
            const int y = o.y / 16;
            const int floor = cell_code(x, y);
            int dx = sign(o.xd);
            int dy = sign(o.yd);
            const auto blocked = [&] { return cell_code(x + dx, y + dy) != floor; };
            if (dx == 0 && dy == 0) {
                if (random() % 2 == 0) {
                    dx = 1;
                } else {
                    dy = 1;
                }
            }
            if (blocked()) {
                const int turn = (random() % 2) * 2 - 1;
                const int turned_dy = dx * turn;
                dx = dy * turn;
                dy = turned_dy;
                if (blocked()) {
                    dx = -dx;
                    dy = -dy;
                    if (blocked()) {
                        dx = -sign(o.xd);
                        dy = -sign(o.yd);
                        if (blocked()) {
                            dx = 0;
                            dy = 0;
                        }
                    }
                }
            }
            o.xd = o.counter * dx;
            o.yd = o.counter * dy;
        }
        try_move(n, o.x + o.xd, o.y + o.yd);
        return 1;
    default:
        return 0;
    }
}

int Game::msg_cloud(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw(0xE0A, o.x, o.y);
    } else if (message == kUpdate) {
        o.counter = (o.counter + 1) & 15;
        if ((o.counter & 1) == 0) {
            return 0;
        }
        if (!just_move(n, o.x + o.xd, o.y)) {
            o.xd = -o.xd;
        }
        return 1;
    }
    return 0;
}

int Game::msg_paul(int n, int message, int) {
    if (message == kDraw) {
        draw(table(kPaul) + obj(n).state, obj(n).x, obj(n).y);
    }
    return 0;
}

int Game::msg_text(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        screen_.font_color(gamevp_, o.xd, o.yd);
        if (o.kind == kText6) {
            screen_.print(gamevp_, o.x, o.y + 1, 2, o.inside);
        } else {
            screen_.print(gamevp_, o.x, o.y, 1, o.inside);
        }
    } else if (message == kUpdate && o.counter > 0) {
        --o.counter;
        if (o.counter <= 0) {
            kill_object(n);
            return 1;
        }
    }
    return 0;
}

int Game::msg_txtmsg(int n, int message, int) {
    Object& o = obj(n);
    if (message == kTouch) {
        if (o.state == 0) {
            bottom_message(o.inside, 7);
            sound(3, 0x14);
        }
        o.state = 8;
    } else if (message == kUpdate) {
        if (o.state > 0) {
            --o.state;
        }
        return 1;
    }
    return 0;
}

int Game::msg_mapdemo(int n, int message, int) {
    static constexpr std::array<int, 2> kBase = {16, 20};
    static constexpr std::array<int, 2> kCount = {4, 3};
    Object& o = obj(n);
    if (message == kDraw) {
        const int which = o.xd & 1;
        for (int i = 0; i < pick(kCount, which); ++i) {
            draw(pick(kBase, which) + table(kMapDemo) + i + 0x4000, o.x + i * 16, o.y);
        }
    } else if (message == kUpdate) { // stays at a fixed place on the screen
        const int left = view_.ox + scrollxd_;
        o.x = (recorded_ ? left : picture_origin(left)) + 16;
        o.y = view_.oy + scrollyd_ + 4;
        return 1;
    }
    return 0;
}

int Game::msg_macrotrig(int, int, int) {
    return 0;
}

// ---- Switches, doors, checkpoints --------------------------------------------------------------

int Game::msg_checkpoint(int n, int message, int z) {
    Object& o = obj(n);
    Object& player = obj(0);
    if (message == kTouch && z == 0) {
        if (o.state == 3) { // end of the episode
            gameover_ = 2;
        } else if (o.counter != pl_.level) {
            // on the PC speaker every level has its own tune
            sound(4, host_.audio().sounds == AudioDevice::kSpeaker ? o.counter + 0x32 : 5);
            if (o.counter != 0) {
                pl_.level = o.counter;
            }
            if (player.kind == kTiny) {
                move_object(0, o.xd, o.yd);
            } else {
                player.x = o.x;
                player.y = o.y - 16;
                player.state = kBegin;
                player.statecount = 0;
            }
            if (o.inside_pointer != 0) {
                newlevel_ = o.inside;
            }
        }
    } else if (message == kUpdate) {
        if (player.x < o.x + o.xl && o.x < player.x + player.xl && player.y < o.y + o.yl && o.y < player.y + player.yl) {
            o.xd = player.x;
            o.yd = player.y;
        }
    }
    return 0;
}

int Game::msg_pad(int n, int message, int z) {
    const Object& o = obj(n);
    if (message == kTouch && z == 0) {
        send_trigger(o.counter, o.state == -1 ? kTriggerOff : o.state == 1 ? kTriggerOn : kTrigger, n);
    }
    return 0;
}

int Game::msg_switch(int n, int message, int z) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kSwitch) + o.state, o.x, o.y);
    } else if (message == kTouch && z == 0) {
        if (dy1_ != 0) {
            obj(0).yd = 0;
        }
        once_message(first_switch_, "Press UP/DOWN to toggle switch", 2);
        if (dy1_ < 0 && o.state == 1) {
            o.state = 0;
            sound(2, 0x17);
            send_trigger(o.counter, o.xd == 1 ? kTrigger : kTriggerOn, n);
        } else if (dy1_ > 0 && o.state == 0) {
            o.state = 1;
            sound(2, 0x18);
            send_trigger(o.counter, o.xd == 1 ? kTrigger : kTriggerOff, n);
        }
    }
    return 0;
}

int Game::msg_button(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kButton) + 1 - o.state + (o.xd > 0 ? 2 : 0), o.x, o.y);
    } else if (message == kTouch) {
        if (o.substate == 0) {
            o.state = 1 - o.state;
            send_trigger(o.counter, o.state == 1 ? kTriggerOff : kTriggerOn, n);
            sound(3, 0x2C);
        }
        o.substate = 3;
    } else if (message == kUpdate && o.substate > 0) {
        --o.substate;
    }
    return 0;
}

int Game::msg_door(int n, int message, int) {
    Object& o = obj(n);
    const int x = o.x / 16;
    const int y = o.y / 16;
    switch (message) {
    case kDraw:
        if (o.state != 0) { // the two halves slide apart behind the wall
            draw_cell(x, y);
            draw_cell(x, y + 1);
            draw(info_[0xA1].shape, o.x, o.y - o.state);
            draw(info_[0xA2].shape, o.x, o.y + o.state + 16);
            draw_cell(x, y - 1);
            draw_cell(x, y + 2);
        }
        return 0;
    case kUpdate:
        if (o.state == 0) {
            return 0;
        }
        ++o.state;
        if (o.state > 16) {
            kill_object(n);
        }
        return 1;
    case kTrigger:
        if (o.state != 0) {
            return 0;
        }
        if (cell_code(x, y) == 0xBE) { // a gate on the map
            if (take_inventory(kItemGem)) {
                sound(3, 0x24);
                once_message(first_gate_, "THE GATE OPENS", 1);
                set_cell(x, y, (cell(o.xd + x, o.yd + y) & 0x3FFF) | kDirty);
                kill_object(n);
            } else {
                once_message(first_no_gem_, "YOU NEED A GEM TO PASS", 1);
            }
        } else if (take_inventory(kItemKey)) {
            once_message(first_door_, "THE DOOR OPENS", 1);
            sound(3, 0x0C);
            o.state = 1;
            for (int i = 0; i < 2; ++i) {
                set_cell(x, y + i, (cell(x - 1, y + i) & 0x3FFF) | kDirty);
            }
        } else {
            once_message(first_no_key_, "THE DOOR IS LOCKED", 2);
        }
        return 1;
    default:
        return 0;
    }
}

int Game::msg_falldoor(int n, int message, int) {
    Object& o = obj(n);
    switch (message) {
    case kDraw:
        draw(0xE10, o.x, o.y);
        return 0;
    case kUpdate:
        if (o.state == 0) {
            return 0;
        }
        if (!just_move(n, o.x, o.y + 4)) {
            sound(3, 0x0E);
            set_cell(o.x / 16, o.y / 16, o.counter | kDirty);
            kill_object(n);
        } else if ((o.y & 15) == 0) {
            set_cell(o.x / 16, o.y / 16 - 1, o.counter | kDirty);
        }
        return 1;
    case kTrigger:
        o.state = 1;
        o.counter = cell_code(o.x >> 4, (o.y >> 4) - 1);
        sound(3, 0x0D);
        return 1;
    default:
        return 0;
    }
}

// Extends or removes a row of cells: a bridge, or a wall when xd is zero.
int Game::msg_bridger(int n, int message, int z) {
    const Object& o = obj(n);
    int x = o.x / 16;
    int y = o.y / 16;
    const int built = o.xd == 0 ? 0x8C : 0x1B0;
    int from = 0;
    int to = 0;
    switch (message) {
    case kTriggerOn:
        from = cell_code(x, y);
        to = built;
        break;
    case kTriggerOff:
        from = built;
        break;
    case kTrigger:
        if (cell_code(x, y) == built) {
            from = built;
        } else {
            from = cell_code(x, y);
            to = built;
        }
        if (obj(z).kind == kPad) {
            kill_object(z);
        }
        break;
    default:
        return 0;
    }
    if (to == 0) { // restore the background found at either end
        for (const int side : {-1, 1}) {
            const int cx = o.yd * side + x;
            const int cy = o.xd * side + y;
            if ((cell_flags(cx, cy) & 3) == 3) {
                to = cell_code(cx, cy);
            }
        }
    }
    for (int steps = 0; cell_code(x, y) == from && steps < Board::kColumns * Board::kRows; ++steps) {
        set_cell(x, y, to | kDirty);
        x += o.xd;
        y += o.yd;
    }
    return 1;
}

int Game::msg_elev(int n, int message, int z) {
    constexpr int kShaft = 0x8A;
    Object& o = obj(n);
    Object& player = obj(0);
    const int x = o.x >> 4;
    const int y = o.y >> 4;
    const auto go_down = [&] {
        set_cell(x, y + 1, (cell(x, y) & 0x3FFF) | kDirty);
        move_object(n, o.x, o.y + 16);
    };
    switch (message) {
    case kDraw:
        draw(0xE2C, o.x, o.y);
        return 0;
    case kTouch:
        if (obj(z).kind == kPlayer) {
            o.state = 6;
            once_message(first_elevator_, "Press UP/DOWN to use elevator", 2);
            if (dy1_ < 0) {
                obj(z).yd = 0;
                if (o.substate != dy1_) {
                    sound(2, 0x1D);
                }
                if (just_move(0, player.x, (y - 2) * 16)) {
                    move_object(n, o.x, o.y - 16);
                    set_cell(x, y, kShaft | kDirty);
                }
            } else if (dy1_ > 0) {
                obj(z).yd = 0;
                if (o.substate != dy1_) {
                    sound(2, 0x1E);
                }
                if (cell_code(x, y + 1) == kShaft) {
                    go_down();
                    just_move(0, player.x, y << 4);
                }
            }
            o.substate = dy1_;
        }
        return 1;
    case kUpdate:
        if (o.state > 0) {
            --o.state;
        }
        if (o.state == 0 && cell_code(x, y + 1) == kShaft && o.counter != -1) {
            go_down();
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}

} // namespace jill
