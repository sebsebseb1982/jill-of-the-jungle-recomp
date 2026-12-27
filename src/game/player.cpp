#include "game/game.h"

#include <algorithm>

namespace jill {
namespace {

constexpr int table(Kind kind) {
    return kKinds[kind].table * 0x100;
}

} // namespace

// Flag 1: the player may use an item. Flag 2: the player is helpless and cannot be hurt.
bool Game::state_has(int state, int flag) {
    static constexpr std::array<int, 6> kFlags = {1, 0, 1, 0, 2, 2};
    return state >= 0 && state < static_cast<int>(kFlags.size()) && (kFlags[static_cast<std::size_t>(state)] & flag) != 0;
}

void Game::calc_scroll(int look) {
    const Object& player = obj(0);
    const int step = player.xl == 4 ? 4 : 8;
    if (player.x < gamevp_.ox + 0x58) {
        if (gamevp_.ox > 7) {
            scrollxd_ = -step;
        }
    } else if (gamevp_.ox + scrnxs_ * 16 - 0x68 < player.x && gamevp_.ox < (0x7F - scrnxs_) * 16) {
        scrollxd_ = step;
    }
    const int limit = (0x41 - scrnys_) * 16;
    const int lowest = std::clamp(player.y - scrnys_ * 16 + 0x60, 0, limit);
    const int highest = std::clamp(player.y - 0x20, 0, limit);
    const int wanted = gamevp_.oy + look;
    if (wanted >= lowest && wanted <= highest) {
        scrollyd_ = look;
    } else if (highest < gamevp_.oy) {
        scrollyd_ = highest - gamevp_.oy;
    } else if (gamevp_.oy < lowest) {
        scrollyd_ = lowest - gamevp_.oy;
    }
}

// ---- Jill --------------------------------------------------------------------------------------

void Game::draw_player(const Object& o) {
    static constexpr std::array<int, 7> kClimbFrames = {24, 24, 25, 26, 26, 25, 25};
    static constexpr std::array<int, 21> kBurnFrames = {72, 73, 72, 73, 72, 72, 73, 72, 73, 73, 72,
                                                  72, 72, 73, 73, 73, 74, 74, 74, 74, 74};
    int shape = table(kPlayer);
    switch (o.state) {
    case kStand:
        if (o.statecount < 0) { // landing
            shape += o.info1 == 0 ? 0x3C : 0x24 + (o.info1 < 1 ? 0 : 8);
            if (o.statecount == -4 || o.statecount == -5) {
                shape += 1;
            }
        } else if (o.yd < 0) {
            shape += 0x13;
        } else if (o.yd == 3) {
            shape += 0x3D;
        } else if (o.yd > 0) {
            shape += 0x12;
        } else if (o.info1 == 0 || (o.xd == 0 && o.statecount > 2)) {
            if (o.statecount < 0x14 && o.info1 != 0) {
                shape += (o.info1 > 0) + 0x14;
            } else if (o.statecount < 0x97) {
                shape += 0x10;
            } else if (o.statecount < 0x10D) {
                shape += 0x11;
            } else {
                shape += episode_.exe().word("_fidgetseq", static_cast<std::size_t>(fidget_ * 4 + ((o.statecount / 2) & 3)));
            }
        } else if (o.substate == 8) {
            shape += (o.xd > 0) + 0x14;
        } else {
            shape += (o.substate & 7) + (o.xd < 1 ? 0 : 8);
        }
        break;
    case kJump:
        if (o.xd == 0) {
            shape += o.substate == 0 ? 0x38 : o.substate == 1 ? 0x39 : o.yd < 1 ? 0x3A : 0x3C;
        } else {
            shape += o.substate == 0 ? 0x20 : o.substate == 1 ? 0x21 : o.yd < 1 ? 0x22 : 0x24;
            if (o.xd > 0) {
                shape += 8;
            }
        }
        break;
    case kClimbing:
        shape += kClimbFrames[static_cast<std::size_t>(std::clamp<int>(o.substate, 0, 6))];
        break;
    case kBegin: { // rises out of the ground
        shape += o.statecount < 16 ? 0x13 : o.statecount < 24 ? 0x10 : 0x12;
        Viewport clipped = gamevp_;
        clipped.yl = o.y + o.yl - gamevp_.oy;
        screen_.shape(clipped, shape, o.x, o.y + 0x21 - o.statecount);
        return;
    }
    case kDie:
        if (o.statecount == 0) {
            draw(shape + 0x42, o.x, o.y);
            return;
        }
        if (o.substate == kHurt) {
            shape += o.statecount / 4 + 0x30;
        } else if (o.substate == kDrown) {
            shape += o.statecount / 4 + 0x40;
        } else if (o.substate == kBurn) {
            draw(shape + kBurnFrames[static_cast<std::size_t>(std::clamp<int>(o.statecount, 0, 20))], o.x, o.y + 16);
            return;
        }
        break;
    default:
        break;
    }
    draw(shape, o.x, o.y);
    if (o.counter > 0) { // dust
        draw(0xE29 - o.counter / 2, o.x, o.y + 0x1A);
    }
}

void Game::update_player_standing(int n, bool& changed, int& look) {
    Object& o = obj(n);
    const auto falls = [&] { return can_do(n, o.x, align16(o.y) + 16, 3) == 3; };
    if (can_do(n, o.x, o.y, 1) == 0) {
        o.substate = -1;
        o.info1 = 0;
    }
    if (o.yd != 0) {
        o.yd -= sign(o.yd);
        changed = true;
    }
    if (o.statecount < 0) {
        changed = true;
        if (o.statecount == -1) {
            o.statecount = 3;
        }
    } else if (o.xd == 0) {
        if (dx1_ != 0) { // turns before walking
            o.substate = 7;
            o.xd = dx1_;
            o.statecount = 0;
            changed = true;
            return;
        }
        if (o.statecount >= 0x12D) {
            o.info1 = 0;
            o.statecount = 0x14;
            changed = true;
        } else if (o.statecount >= 0x10C || o.statecount == 3) {
            changed = true;
        } else if (o.statecount == 0x102) {
            fidget_ = random() % 4;
            bottom_message(episode_.exe().far_text("_fidgetmsg", static_cast<std::size_t>(fidget_)), 2);
            bottime_ = 25;
        }
        if (falls()) {
            changed = true;
            o.state = kJump;
            o.yd = 0;
            o.substate = 2;
        }
    } else if (dx1_ == 0) {
        if (o.statecount > 1 && o.substate != 0) {
            changed = true;
            o.xd = 0;
            o.substate = 0;
            o.statecount = 0;
        }
    } else {
        changed = true;
        if (o.xd == dx1_) {
            if (can_do(n, o.x + dx1_ * 8, o.y, 1) != 0) {
                o.x += dx1_ * 8;
                o.yd = 0;
            }
            o.substate = (o.substate + 1) & 7;
            o.statecount = 0;
        } else {
            o.info1 = o.xd;
            o.xd = 0;
            o.statecount = 4;
        }
    }
    if (falls()) {
        changed = true;
        o.state = kJump;
        o.yd = 0;
        o.substate = 0;
    }
    if (key_ == key::kSpace && count_inventory(kItemBag) != 0) { // puts the bag down
        add_object(kToken, obj(0).info1 * 16 + obj(0).x, obj(0).y + 16);
        const int bag = numobjs_ - 1;
        obj(bag).counter = kItemBag;
        if (try_move(bag, obj(bag).x, obj(bag).y) == 0) {
            kill_object(bag);
        } else {
            for (int i = 0; i < bag; ++i) {
                if (obj(i).kind == kToken && obj(i).counter == kItemBag) {
                    kill_object(i);
                }
            }
        }
    }
    if (fire1_ != 0) {
        fire1off_ = 1;
        changed = true;
        o.state = kJump;
        o.yd = -(count_inventory(kItemJump) * 4 + 16);
        o.substate = 0;
        o.xd = dx1_;
        sound(1, 1);
        return;
    }
    if (dy1_ == 0) {
        return;
    }
    if ((o.x & 15) == 0 && can_do(n, o.x, o.y + dy1_ * 4, 1) != 0 && can_do(n, o.x, o.y + dy1_ * 4, 4) == 0) {
        changed = true;
        move_object(n, o.x, o.y + dy1_ * 4);
        o.state = kClimbing;
        o.substate = 3;
    }
    if (o.state == kStand && o.xd == 0) { // looks up or down
        o.yd = std::clamp(o.yd + dy1_ * 2, -3, 3);
        o.xd = 0;
        o.info1 = 0;
        o.statecount = 3;
        if (o.yd >= 2) {
            look = 2;
        } else if (o.yd < -1) {
            look = -2;
        }
    }
}

void Game::update_player_jumping(int n, bool& changed) {
    Object& o = obj(n);
    changed = true;
    o.counter = 0;
    if ((o.x & 15) == 0 && can_do(n, o.x, o.y, 4) == 0) {
        o.state = kClimbing;
        o.substate = 6;
        return;
    }
    ++o.substate;
    if (o.substate <= 2) {
        return;
    }
    o.yd += 2;
    if (o.yd > 16) {
        o.yd = 16;
    }
    if (dx1_ != 0) {
        o.substate = 2;
        o.xd = dx1_;
    }
    if (o.substate > 8) {
        o.xd = 0;
    }
    if (try_move_y(n, o.x + dx1_ * 8, o.y + o.yd)) {
        return;
    }
    if (o.yd < 0) {
        const int ceiling = align16(o.y - 1);
        if (o.y == ceiling || !try_move_y(n, o.x + dx1_ * 8, ceiling)) {
            o.yd = 0;
        }
        return;
    }
    if ((o.y & 15) == 0 || !try_move_y(n, o.x + dx1_ * 8, align16(o.y) + 16)) {
        o.state = kStand;
        o.counter = 6;
        o.statecount = (o.yd < 16 ? -4 : -7) + (dx1_ != 0);
        o.xd = 0;
        o.yd = 0;
        sound(1, 2);
    }
}

void Game::update_player_climbing(int n, bool& changed) {
    static constexpr std::array<int, 7> kRise = {4, 0, 0, 6, 4, 4, 0};
    Object& o = obj(n);
    if (dx1_ != 0) {
        if (o.substate != 6 && can_do(n, o.x + dx1_ * 8, o.y, 1) != 0) {
            o.counter = 0;
            changed = true;
            move_object(n, o.x + dx1_ * 8, o.y);
            o.state = kJump;
            o.substate = 2;
            o.xd = dx1_;
            if (fire1_ == 0) {
                o.yd = -4;
            } else {
                fire1off_ = 1;
                o.yd = -12;
                sound(1, 1);
            }
        }
        return;
    }
    o.xd = 0;
    if (o.substate == 6) {
        o.substate = 0;
    }
    if (dy1_ != 0) {
        int y = dy1_ < 0 ? o.y - kRise[static_cast<std::size_t>(std::clamp<int>(o.substate, 0, 6))] : o.y + 4;
        if (can_do(n, o.x, y, 1) == 0) {
            y = dy1_ < 1 ? align16(o.y - 1) : align16(o.y) + 16;
            if (can_do(n, o.x, y, 1) == 0) {
                y = 0;
            }
        }
        if (y != 0) {
            if (dy1_ < 0) {
                o.substate += dy1_;
                if (o.substate > 5) {
                    o.substate = 0;
                }
            } else {
                o.substate = 2;
            }
            changed = true;
            move_object(n, o.x, y);
            if (can_do(n, o.x, o.y, 4) != 0) {
                o.state = kStand;
                o.xd = 0;
                o.info1 = 0;
            }
        }
    }
    if (o.substate < 0) {
        o.substate = 5;
    } else if (o.substate > 6) {
        o.substate = 6;
    }
}

int Game::update_player_dying(int n) {
    Object& o = obj(n);
    if (o.statecount == 0 && o.substate == kBurn) { // falls to the floor first
        o.yd = std::min(o.yd + 2, 16);
        if (just_move(n, o.x, o.y + o.yd)) {
            o.statecount = -1;
        }
    } else if (o.statecount == 1 && o.substate == kBurn) {
        o.xl = 32;
        o.yl = 32;
        move_object(n, o.x, o.y + 16);
    } else if (o.statecount > 19) {
        pl_.health = 6;
        reenter(true);
    }
    ++o.statecount;
    return 1;
}

void Game::use_item(int n) {
    const Object& o = obj(n);
    int blades = 0;
    for (int i = 0; i < numscrnobjs_; ++i) {
        blades += obj(scrnobjs_[static_cast<std::size_t>(i)]).kind == kSpinBlade;
    }
    if (blades < count_inventory(kItemBlade)) {
        add_object(kSpinBlade, o.x + o.info1 * 12 + 4, o.y + 2);
        last_object().xd = o.info1 * 6;
        sound(2, 0x22);
    } else if (!take_inventory(kItemKnife)) {
        sound(2, 3);
    } else if (const int knife = add_object(kKnife, o.x + o.info1 * 12 + 4, o.y + 2); knife != 0) {
        if (can_do(knife, obj(knife).x, obj(knife).y, 1) == 1) {
            last_object().xd = o.info1 * 8;
            last_object().statecount = 3;
        } else {
            kill_object(knife);
            add_inventory(kItemKnife);
        }
        sound(2, 8);
    }
}

int Game::msg_player(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        draw_player(o);
        return 0;
    }
    if (message != kUpdate) {
        return 0;
    }
    bool changed = false;
    int look = 0;
    switch (o.state) {
    case kStand:
        update_player_standing(n, changed, look);
        break;
    case kJump:
        update_player_jumping(n, changed);
        break;
    case kClimbing:
        update_player_climbing(n, changed);
        break;
    case kBegin:
        o.xl = kKinds[kPlayer].xl;
        o.yl = kKinds[kPlayer].yl;
        if (o.statecount > 31) {
            o.state = kStand;
            o.xd = 0;
            o.info1 = 0;
            o.yd = 0;
        }
        changed = true;
        break;
    case kDie:
        return update_player_dying(n);
    default:
        break;
    }
    if (o.xd != 0) {
        o.info1 = o.xd;
    }
    if (fire2_ != 0 && state_has(o.state, 1)) {
        fire2off_ = 1;
        if (o.info1 != 0) {
            use_item(n);
        }
    }
    ++o.statecount;
    if (o.counter != 0) {
        changed = true;
        --o.counter;
    }
    touch_background(0);
    calc_scroll(look);
    return changed;
}

// ---- Other bodies ------------------------------------------------------------------------------

void Game::transform(int item) {
    Object& o = obj(0);
    const int kind = item == kItemFrog ? kJillFrog : item == kItemBird ? kJillBird : item == kItemFish ? kJillFish : kPlayer;
    if (o.kind == kind) {
        return;
    }
    const auto old_kind = o.kind;
    const Word old_xl = o.xl;
    const Word old_yl = o.yl;
    const int x = o.x & ~7;
    int y = o.y + o.yl - kKinds[kind].yl;
    o.kind = static_cast<std::int8_t>(kind);
    o.xl = kKinds[kind].xl;
    o.yl = kKinds[kind].yl;
    if (can_do(0, x, y, 1) == 0) {
        y = o.y;
        if (can_do(0, x, y, 1) == 0) {
            o.kind = old_kind;
            o.xl = old_xl;
            o.yl = old_yl;
            return;
        }
    }
    add_inventory(item);
    o.state = kStand;
    o.substate = 0;
    o.counter = 0;
    o.xd = 0;
    o.yd = 0;
    o.x = x;
    o.y = y;
    for (int i = 0; i < kItemCount; ++i) {
        if (episode_.exe().word("_inv_xfm", static_cast<std::size_t>(i)) != 0) {
            while (take_inventory(i)) {
            }
        }
    }
    explode1(o.x, o.y, 10);
    bottom_message(episode_.exe().far_text("_inv_getmsg", static_cast<std::size_t>(item)), 7);
}

// The small figure of the map.
int Game::msg_tiny(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        int step = o.xd == 0 ? (o.statecount & 1) + (o.yd < 0 ? 6 : 4) : (o.statecount & 3) + (o.xd < 0 ? 8 : 0);
        draw(table(kTiny) + step, o.x, o.y + 2);
    } else if (message == kUpdate) {
        if (dx1_ != 0 || dy1_ != 0) {
            o.statecount = (o.statecount + 1) & 3;
            o.xd = dx1_;
            if (dx1_ != 0 && o.counter != 0) { // absorbs steps so that the view stays aligned
                if (dx1_ > 0 && o.counter > 16) {
                    --o.counter;
                    dx1_ = 0;
                } else if (dx1_ < 0 && o.counter < 16) {
                    ++o.counter;
                    dx1_ = 0;
                } else if (o.counter == 16) {
                    dx1_ *= 2;
                    o.counter = 0;
                }
            }
            o.yd = dy1_;
            if (can_do(n, o.x + dx1_ * 2, o.y + dy1_ * 2, 0x200) != 0) {
                o.x += dx1_ * 2;
                o.y += dy1_ * 2;
            }
        }
        calc_scroll(0);
        if (scrollxd_ > 0) {
            o.counter = 17;
        } else if (scrollxd_ < 0) {
            o.counter = 15;
        }
        touch_background(0);
    }
    return 1;
}

int Game::msg_jillfish(int n, int message, int) {
    static constexpr std::array<int, 4> kFrame = {0, 1, 2, 1};
    Object& o = obj(n);
    if (message == kDraw) {
        draw(kFrame[static_cast<std::size_t>(o.counter & 3)] + table(kJillFish) + (o.substate > 0 ? 3 : 0), o.x, o.y);
        return 0;
    }
    if (message != kUpdate) {
        return 0;
    }
    o.counter = (o.counter + 1) & 3;
    const bool in_water = fish_do(n, o.x, o.y);
    if (o.xd != 0) {
        o.substate = o.xd;
    }
    o.xd = dx1_ * 8;
    if (in_water) {
        o.yd += dy1_ * 2 + (o.yd < 2);
        if (random() % 4 == 0) {
            add_object(kBubble, o.x + 6, o.y - 2);
        }
    } else {
        o.yd += 2;
    }
    if (fire1_ != 0 && in_water) {
        fire1off_ = 1;
        sound(1, 0x25);
        o.yd = -2;
    }
    if (fire2_ != 0) {
        fire2off_ = 1;
        sound(1, 0x26);
        add_object(kFishBullet, o.x + (o.substate < 0 ? 32 : 0) - 8, o.y);
        last_object().xd = sign(o.substate) * 8 + sign(o.xd) * 4;
    }
    o.yd = std::clamp<int>(o.yd, -8, 8);
    const int x = o.x + o.xd;
    const int y = o.y + o.yd;
    if (!just_move(n, o.x, y) && o.yd != 0) {
        const int edge = o.yd < 0 ? align16(y + 16) : align16(y) + 16 - o.yl;
        if (!just_move(n, o.x, edge)) {
            o.yd = 0;
        }
    }
    fish_do(n, x, o.y);
    calc_scroll(0);
    return 1;
}

int Game::msg_jillspider(int, int, int) {
    return 0;
}

int Game::msg_jillfrog(int n, int message, int) {
    Object& o = obj(n);
    if (message == kDraw) {
        int shape = table(kJillFrog) + (o.info1 < 1 ? 3 : 0);
        if (o.state == 1) {
            shape += o.yd < 1 ? 1 : 2;
        }
        draw(shape, o.x, o.y);
        return 0;
    }
    if (message != kUpdate) {
        return 0;
    }
    if (o.xd != 0) {
        o.info1 = o.xd;
    }
    o.xd = dx1_ * ((o.x & 7) == 0 && o.xd != 0 ? 8 : 4);
    if (can_do(n, o.x, o.y + 1, 3) == 3) {
        ++o.yd;
        if (o.yd > 12) {
            o.yd = 12;
        }
    } else if (fire1_ == 0 && fire2_ == 0) {
        o.yd = -8;
        sound(1, 0x12);
    } else {
        o.yd = -12;
        sound(1, 0x2B);
    }
    const int x = o.x + o.xd;
    const int y = o.y + o.yd;
    if ((try_move(n, x, y) & 3) == 0) {
        if (o.yd >= 0) {
            try_move(n, x, align16(y) + 16 - o.yl);
            o.counter = 0;
        }
        o.yd = 0;
    }
    calc_scroll(0);
    return 1;
}

int Game::msg_jillbird(int n, int message, int) {
    static constexpr std::array<int, 6> kWing = {0, 1, 2, 3, 2, 1};
    Object& o = obj(n);
    if (message == kDraw) {
        draw(table(kPhoenix) + kWing[static_cast<std::size_t>(std::clamp<int>(o.counter, 0, 5))] + (o.substate < 0 ? 4 : 0), o.x, o.y);
        return 0;
    }
    if (message != kUpdate) {
        return 0;
    }
    if (o.xd != 0) {
        o.substate = o.xd;
    }
    ++o.counter;
    if (o.counter > 5) {
        o.counter = 0;
    }
    o.xd = dx1_ * ((o.x & 7) == 0 && o.xd != 0 ? 8 : 4);
    ++o.yd;
    if (fire1_ != 0 || fire2_ != 0) {
        fire1off_ = 1;
        sound(1, 0x0F);
        o.yd = -6;
    }
    if (fire2_ != 0) {
        fire2off_ = 1;
        sound(1, 0x22);
        add_object(kFireBullet, sign(o.substate) * 24 + o.x, o.y);
        last_object().xd = sign(o.substate) * 8;
        last_object().yd = dy1_ * 2;
    }
    o.yd = std::clamp<int>(o.yd, -8, 8);
    int x = o.x + o.xd;
    if (!just_move(n, x, o.y)) {
        x = o.x;
    }
    if (o.yd != 0) {
        const int y = o.y + o.yd;
        if (!just_move(n, x, y)) {
            const int edge = o.yd < 0 ? align16(y + 16) : align16(y) + 16 - o.yl;
            if (edge == y || !just_move(n, x, edge)) {
                o.yd = 0;
            }
        }
    }
    if (object_do(n, o.x, o.y, 0x4000) != 0x4000) { // water kills the bird
        ouch(256, kDrown);
    }
    calc_scroll(0);
    return 1;
}

} // namespace jill
