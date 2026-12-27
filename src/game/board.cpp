#include "game/game.h"

#include <algorithm>
#include <cstdlib>

namespace jill {

int Game::random() {
    seed_ = seed_ * 0x015A4E35U + 1U;
    return static_cast<int>((seed_ >> 16U) & 0x7FFFU);
}

// ---- Cells -------------------------------------------------------------------------------------

// Coordinates are combined first, as in the original: a row outside 0..63 reads the next column.
int Game::cell(int x, int y) const {
    const int index = x * Board::kRows + y;
    return index >= 0 && index < static_cast<int>(bd_.size()) ? bd_[static_cast<std::size_t>(index)] : 0;
}

void Game::set_cell(int x, int y, int value) {
    const int index = x * Board::kRows + y;
    if (index >= 0 && index < static_cast<int>(bd_.size())) {
        bd_[static_cast<std::size_t>(index)] = static_cast<std::uint16_t>(value);
    }
}

void Game::mark_cell(int x, int y) {
    set_cell(x, y, cell(x, y) | kDirty);
}

void Game::mark_all_cells() {
    for (auto& value : bd_) {
        value |= kDirty;
    }
}

const Game::CellInfo& Game::cell_info(int raw) const {
    static constexpr CellInfo kSolid{0x4700, 0};
    const std::size_t index = static_cast<std::size_t>(raw & 0x1FFF); // the original's 16-bit "raw * 8"
    return index < info_.size() ? info_[index] : kSolid;
}

int Game::cell_flags(int x, int y) const {
    const int index = x * Board::kRows + y;
    return index >= 0 && index < static_cast<int>(bd_.size()) ? cell_info(cell(x, y)).flags : 0;
}

void Game::init_info() {
    info_.fill(CellInfo{});
    for (const TileRecord& tile : episode_.tiles()) {
        if (static_cast<std::size_t>(tile.code) < info_.size()) {
            CellInfo& info = info_[static_cast<std::size_t>(tile.code)];
            info.shape = tile.shape;
            info.flags ^= tile.flags;
        }
    }
}

void Game::init_board() {
    bd_.fill(kDirty);
    for (Viewport* viewport : {&view_, &gamevp_}) {
        viewport->ox = 0;
        viewport->oy = 0;
    }
}

int Game::block(int x, int y, int message) {
    const int raw = cell(x, y);
    const int code = raw & 0x3FFF;
    if (message == kDraw) {
        draw_block(x, y, raw);
        return 0;
    }
    if (message == kUpdate) {
        return update_block(x, y, code);
    }
    if (message == kTouch) {
        if (code >= 0x186 && code <= 0x18B) { // lava
            ouch(16, kDrown);
            explode2(0);
        } else if (code == 0x141 || code == 0x142 || code == 0x155 || code == 0x156 || code == 0xA6) {
            ouch(16, kBurn);
        } else if (code >= 0x190 && code <= 0x197) { // deep water
            if (obj(0).kind != kJillFrog && obj(0).kind != kJillFish) {
                ouch(16, kDrown);
            }
        } else if (code >= 0x198 && code < 0x1A4) { // shallow water
            if (Word(gamecount_ - lastwater_) > 10) {
                sound(2, 4);
            }
            lastwater_ = gamecount_;
        }
    }
    return 0;
}

void Game::draw_block(int x, int y, int raw) {
    static constexpr std::array<int, 4> kPoof = {-1, -2, -1, 0};
    const int code = raw & 0x3FFF;
    const int left = x << 4;
    const int top = y << 4;
    const int shape = cell_info(raw).shape;
    if (code == 0x15F || code == 0x160) { // fire vents
        const int time = (gamecount_ + (code == 0x160 ? -x : x)) & 0x1F;
        draw(time < 0x10 ? shape + kPoof[static_cast<std::size_t>(time / 4)] : shape, left, top);
    } else if (code >= 100 && code < 0x67) {
        draw(cell_info(cell(x - 1, y)).shape, left, top);
        draw(shape ^ 0x4000, left, top);
    } else if (code >= 0x67 && code < 0x6A) {
        draw(cell_info(cell(x, y - 1)).shape, left, top);
        draw(shape ^ 0x4000, left, top);
    } else if (code == 0xBE || code == 0xA6 || code == 0x6E) {
        draw(shape + ((gamecount_ >> 2) & 3), left, top);
    } else if (code == 0x2D) {
        draw(shape ^ 0x4000, left, top);
    } else if (code >= 0x14 && code < 0x18) {
        int phase = ((gamecount_ >> 3) - y) % 3;
        if (phase < 0) {
            phase += 3;
        }
        draw(shape + phase, left, top);
        int bit = 1;
        int edges = 0;
        for (int row = y - 1; row <= y + 1; ++row) {
            for (int column = x - 1; column <= x + 1; ++column) {
                const int other = cell_code(column, row);
                if (other < 0x14 || other > 0x17) {
                    edges += bit;
                }
                bit <<= 1;
            }
        }
        if ((edges & 0xAA) == 0xAA) {
            draw(0x2A05, left, top);
        } else if ((edges & 0x0A) == 0x0A) {
            draw(0x2A01, left, top);
        } else if ((edges & 0x22) == 0x22) {
            draw(0x2A02, left, top);
        } else if ((edges & 0x88) == 0x88) {
            draw(0x2A03, left, top);
        } else if ((edges & 0xA0) == 0xA0) {
            draw(0x2A04, left, top);
        }
    }
}

int Game::update_block(int x, int y, int code) {
    const int phase = gamecount_ & 3;
    if (code >= 0x186 && code <= 0x18A && phase == 0) {
        set_cell(x, y, code + 1 > 0x18A ? 0xC186 : (code + 1) | kDirty);
        return 1;
    }
    if (code == 0xBE || (code == 0x6E && phase == 3) || (code == 0xA6 && phase == 1)) {
        return 1;
    }
    if (code == 0x81 && (gamecount_ & 7) == 2) { // blinking platforms
        const int step = (gamecount_ >> 3) & 15;
        info_[0x81].shape = episode_.exe().word("_blinkshtab", static_cast<std::size_t>(step)) + (info_[0x81].shape & 0xFF00);
        info_[0x81].flags |= 2;
        if (step < 8 || step > 12) {
            info_[0x81].flags ^= 2;
        }
        return 1;
    }
    if (code == 0x15F || code == 0x160) {
        const int time = (gamecount_ + (code == 0x160 ? -x : x)) & 0x1F;
        if (time < 0x10) {
            return 1;
        }
        if (time == 0x10) {
            const bool up = code == 0x15F;
            add_object(kFire, x << 4, up ? y * 16 - kKinds[kFire].yl : y * 16 + 16);
            last_object().yd = up ? -1 : 1;
            sound(3, 0x1A);
        }
        return 0;
    }
    if (code == 0x21 && (gamecount_ & 0x3F) == (x & 0x3F)) {
        add_object(kFire, x << 4, y * 16 + 8 - kKinds[kFire].yl);
        last_object().yd = -1;
        sound(3, 0x1A);
        return 0;
    }
    if (code >= 0x190 && code <= 0x1A5 && (gamecount_ & 1) != 0) { // water animation
        int next = code + 1;
        switch (next) {
        case 0x194: next = 0x190; break;
        case 0x198: next = 0x194; break;
        case 0x19C: next = 0x198; break;
        case 0x1A0: next = 0x19C; break;
        case 0x1A3: next = 0x1A0; break;
        case 0x1A6: next = 0x1A3; break;
        default: break;
        }
        set_cell(x, y, next | kDirty);
        return 1;
    }
    return code >= 0x14 && code <= 0x17 && (gamecount_ & 7) == 2;
}

void Game::draw_cell(int x, int y) {
    if (x < 0 || x >= Board::kColumns || y < 0 || y >= Board::kRows) {
        return;
    }
    const CellInfo& info = cell_info(cell(x, y));
    if ((info.flags & 0x10) != 0) {
        block(x, y, kDraw);
    } else {
        draw(info.shape, x << 4, y << 4);
    }
}

// ---- Objects -----------------------------------------------------------------------------------

const KindInfo& Game::kind_of(const Object& object) {
    const int kind = object.kind >= 0 && object.kind < kKindCount ? object.kind : static_cast<int>(kKillMe);
    return kKinds[kind];
}

void Game::init_objects() {
    objs_[0] = Object{};
    numobjs_ = 1;
    obj(0).x = 0x20;
    obj(0).y = 0x20;
    obj(0).xl = kKinds[kPlayer].xl;
    obj(0).yl = kKinds[kPlayer].yl;
    pl_ = PlayerRecord{};
    init_inventory();
}

int Game::add_object(int kind, int x, int y) {
    Object& object = obj(numobjs_);
    object = Object{};
    object.kind = static_cast<std::int8_t>(kind);
    object.x = x;
    object.y = y;
    object.xl = kKinds[kind].xl;
    object.yl = kKinds[kind].yl;
    if (numobjs_ < kMaximumObjects) { // once full, the spare slot is reused and never counted
        ++numobjs_;
    }
    return numobjs_ - 1;
}

void Game::kill_object(int n) {
    obj(n).flags |= kDirty;
    obj(n).kind = kKillMe;
}

void Game::player_kill(int n) {
    add_score(kind_of(obj(n)).score, obj(n).x, obj(n).y);
    note_modified(n);
    kill_object(n);
}

int Game::count_objects(int kind) const {
    return static_cast<int>(std::count_if(objs_.begin(), objs_.begin() + numobjs_, [kind](const Object& o) { return o.kind == kind; }));
}

void Game::note_modified(int n) {
    const Object& o = obj(n);
    for (int y = o.y >> 4; y < (o.y + o.yl + 15) >> 4; ++y) {
        for (int x = o.x >> 4; x < (o.x + o.xl + 15) >> 4; ++x) {
            mark_cell(x, y);
        }
    }
}

void Game::set_object_size(int n) {
    Object& o = obj(n);
    const int length = static_cast<int>(o.inside.size());
    o.xl = kind_of(o).xl;
    o.yl = kind_of(o).yl;
    if (o.kind == kText6) {
        o.xl = length * 6;
    } else if (o.kind == kText8) {
        o.xl = length * 8;
    } else if (o.kind == kScore) {
        o.xl = (static_cast<int>(std::to_string(static_cast<int>(o.state)).size()) + 2) * kKinds[kScore].xl;
    }
}

int Game::find_checkpoint(int level) const {
    for (int i = 0; i < numobjs_; ++i) {
        if (obj(i).kind == kCheckpoint && obj(i).counter == level) {
            return i;
        }
    }
    return 0;
}

void Game::purge_objects() {
    int kept = 0;
    for (int i = 0; i < numobjs_; ++i) {
        const bool dead = obj(i).kind == kKillMe;
        if (i != kept) {
            obj(kept) = obj(i);
        }
        kept += !dead;
    }
    numobjs_ = kept;
}

// ---- Movement ----------------------------------------------------------------------------------

void Game::move_object(int n, int x, int y) {
    Object& o = obj(n);
    // Each bound is only applied to the side that was exceeded, so oversized objects go negative.
    o.y = y < 0 ? 0 : std::min(y, 0x3F0 - o.yl);
    o.x = x < 0 ? 0 : std::min(x, 0x7F0 - o.xl);
}

bool Game::stand_floor(int n, int dx, int dy) const {
    const Object& o = obj(n);
    const int x = o.x + dx;
    const int y = o.y + dy;
    if (((o.yl + y) & 15) != 0) {
        return false;
    }
    for (int column = x >> 4; column < (o.xl + x + 15) >> 4; ++column) {
        if ((cell_flags(column, (o.yl + y - 1) / 16 + 1) & 3) == 3) {
            return false;
        }
    }
    return true;
}

// ANDs the flags of every covered cell. Bit 2 marks one-way floors, which only matter for the rows
// the object is about to enter from above.
int Game::can_do(int n, int x, int y, int mask) const {
    const Object& o = obj(n);
    int ignored = 2;
    int result = 0xFFFF;
    for (int row = y >> 4; row < (o.yl + y + 15) >> 4; ++row) {
        if ((o.y + kind_of(o).yl + 15) >> 4 <= row) {
            ignored = 0;
        }
        for (int column = x >> 4; column < (o.xl + x + 15) >> 4; ++column) {
            result &= (cell_flags(column, row) | ignored) & mask;
        }
    }
    return result;
}

int Game::object_do(int n, int x, int y, int mask) const {
    const Object& o = obj(n);
    int result = 0xFFFF;
    for (int row = y >> 4; row < (o.yl + y + 15) >> 4; ++row) {
        for (int column = x >> 4; column < (o.xl + x + 15) >> 4; ++column) {
            result &= cell_flags(column, row) & mask;
        }
    }
    return result;
}

int Game::try_move(int n, int x, int y) {
    const Object& o = obj(n);
    const int mask = o.y < y ? 3 : 1;
    if (can_do(n, x, y, mask) == mask) {
        move_object(n, x, y);
        return 1;
    }
    if (can_do(n, o.x, y, mask) == mask) {
        move_object(n, o.x, y);
        return 2;
    }
    if (can_do(n, x, o.y, mask) == mask) {
        move_object(n, x, o.y);
        return 4;
    }
    return 0;
}

bool Game::try_move_y(int n, int x, int y) {
    Object& o = obj(n);
    if (can_do(n, x, y, 3) == 3) {
        move_object(n, x, y);
        o.xd = dx1_;
        return true;
    }
    const bool moved = can_do(n, o.x, y, 3) == 3;
    if (moved) {
        move_object(n, o.x, y);
    }
    o.xd = 0;
    return moved;
}

bool Game::just_move(int n, int x, int y) {
    const bool possible = can_do(n, x, y, 1) != 0;
    if (possible) {
        move_object(n, x, y);
    }
    return possible;
}

bool Game::fish_do(int n, int x, int y) {
    const bool possible = object_do(n, x, y, 0x2001) == 0x2001;
    if (possible) {
        move_object(n, x, y);
    }
    return possible;
}

bool Game::crawl(int n, int dx, int dy) {
    const int x = obj(n).x + dx;
    const int y = obj(n).y + dy;
    if (!stand_floor(n, dx, dy) || can_do(n, x, y, 1) != 1) {
        return false;
    }
    move_object(n, x, y);
    return true;
}

bool Game::on_screen(int n) const {
    const Object& o = obj(n);
    const Viewport& view = seen();
    return o.x + o.xl >= view.ox && o.y + o.yl >= view.oy && view.ox + view.xl >= o.x && view.oy + view.yl >= o.y;
}

bool Game::is_shown(const Object& o) const {
    return o.x + o.xl >= gamevp_.ox && o.x <= gamevp_.ox + gamevp_.xl && o.y + o.yl >= gamevp_.oy && o.y <= gamevp_.oy + gamevp_.yl;
}

void Game::seek_player(int n, Word& dx, Word& dy) const {
    const int horizontal = sign(obj(0).x - obj(n).x);
    const int vertical = sign(obj(0).y - obj(n).y);
    dx = horizontal;
    dy = vertical;
}

void Game::point_vector(int target, int from, Word& dx, Word& dy, int size) const {
    const int x = obj(target).x - obj(from).x;
    const int y = obj(target).y - obj(from).y;
    if (x == 0) {
        dx = 0;
        dy = sign(y) * size;
    } else if (y == 0) {
        dx = sign(x) * size;
        dy = 0;
    } else if (std::abs(y) < std::abs(x)) {
        dx = sign(x) * size;
        dy = Word(y * size) / std::abs(x);
    } else {
        dx = Word(x * size) / std::abs(y);
        dy = sign(y) * size;
    }
}

int Game::vector_distance(int a, int b) const {
    return std::abs(obj(a).x - obj(b).x) + std::abs(obj(a).y - obj(b).y);
}

int Game::try_break_wall(int n, int x, int y) {
    const Object& o = obj(n);
    int broken = 0;
    for (int column = x / 16; column <= (o.xl + x) / 16; ++column) {
        for (int row = y / 16; row <= (o.yl + y) / 16; ++row) {
            if (cell_code(column, row) == 0xA7) {
                set_cell(column, row, kDirty);
                if (broken++ == 0) {
                    explode1(column << 4, row << 4, 5);
                    sound(2, 0x31);
                }
            }
        }
    }
    return broken;
}

void Game::touch_background(int n) {
    if (state_has(obj(n).state, 2)) {
        return;
    }
    const Object before = obj(n);
    for (int y = before.y >> 4; y < (before.y + before.yl + 15) >> 4; ++y) {
        for (int x = before.x >> 4; x < (before.x + before.xl + 15) >> 4; ++x) {
            if ((cell_flags(x, y) & 8) != 0) {
                block(x, y, kTouch);
            }
        }
    }
}

// ---- Inventory, score, damage ------------------------------------------------------------------

void Game::add_inventory(int item) {
    if (pl_.inventory_count < 15) {
        statmodflg_ |= kDirty;
        pl_.inventory[static_cast<std::size_t>(static_cast<int>(pl_.inventory_count))] = item;
        ++pl_.inventory_count;
    }
}

bool Game::take_inventory(int item) {
    const auto end = pl_.inventory.begin() + pl_.inventory_count;
    const auto found = std::find_if(pl_.inventory.begin(), end, [item](int owned) { return owned == item; });
    if (found == end) {
        return false;
    }
    std::copy(found + 1, end, found);
    --pl_.inventory_count;
    statmodflg_ |= kDirty;
    return true;
}

int Game::count_inventory(int item) const {
    return static_cast<int>(std::count_if(pl_.inventory.begin(), pl_.inventory.begin() + pl_.inventory_count,
                                          [item](int owned) { return owned == item; }));
}

void Game::init_inventory() {
    pl_.health = 6;
    while (take_inventory(0)) {
    }
}

void Game::add_score(int points, int x, int y) {
    const int n = add_object(kScore, x, y);
    if (n != 0) {
        Object& o = obj(n);
        o.state = points;
        o.counter = 16;
        o.xd = sign(x - obj(0).x) * 2;
        o.yd = 3;
        set_object_size(n);
    }
    statmodflg_ |= kDirty;
    pl_.score += points;
}

void Game::send_trigger(int id, int message, int source) {
    for (int i = 0; i < numobjs_; ++i) {
        if ((kind_of(obj(i)).flags & kTriggered) != 0 && obj(i).counter == id) {
            send(i, message, source);
        }
    }
}

void Game::hit_player(int n) {
    if (obj(n).zaphold == 0 && !state_has(obj(0).state, 2)) {
        ouch(1, kHurt);
    }
    obj(n).zaphold = 3;
}

void Game::explode1(int x, int y, int count) {
    for (int i = 0; i < count; ++i) {
        add_object(kExplosion1, x, y);
        last_object().xd = random() % 7 - 3;
        last_object().yd = random() % 11 - 8;
        last_object().state = random() % 3;
    }
}

void Game::explode2(int n) {
    const Object& o = obj(n);
    add_object(kExplosion2, o.x + (o.xl - kKinds[kExplosion2].xl) / 2, o.y + o.yl - kKinds[kExplosion2].yl);
}

void Game::ouch(int damage, int how) {
    Object& o = obj(0);
    if (o.kind == kTiny || (o.kind == kPlayer && state_has(o.state, 2))) {
        return;
    }
    damage -= count_inventory(kItemShield);
    if (damage <= 0) {
        return;
    }
    statmodflg_ |= kDirty;
    pl_.health -= damage;
    pl_.ouched = 1;
    if (pl_.health > 0) {
        sound(4, 0x13);
        return;
    }
    pl_.health = 0;
    o.kind = kPlayer;
    o.xl = 16;
    o.yl = 32;
    o.state = kDie;
    o.statecount = 0;
    o.substate = how;
    if (how == kDrown) {
        o.y = align16(o.y - 1);
    }
    o.yd = -12;
    sound(4, how + 0x27);
    explode1(o.x, o.y, 10);
}

// ---- Entering a level --------------------------------------------------------------------------

void Game::level_song() {
    const auto is_song = [](const std::string& text) { return !text.empty() && (text[0] == '*' || text[0] == '#' || text[0] == '&'); };
    const int checkpoint = find_checkpoint(pl_.level);
    if (checkpoint > 0 && is_song(obj(checkpoint).inside)) {
        newlevel_ = obj(checkpoint).inside;
    } else if (const Object& start = obj(find_checkpoint(0)); is_song(start.inside)) {
        newlevel_ = start.inside;
    }
}

void Game::reenter(bool died) {
    statmodflg_ |= kDirty;
    const int checkpoint = find_checkpoint(pl_.level);
    const int x = obj(checkpoint).x;
    int y = obj(checkpoint).y;
    if (obj(0).kind != kTiny) {
        y -= 16;
    }
    if (checkpoint > 0 && died && obj(checkpoint).state == 1) {
        const auto score = pl_.old_score;
        const Word level = pl_.level;
        load_board(std::string(curlevel_));
        pl_.score = score;
        pl_.health = 6;
        pl_.level = level;
    }
    pl_.old_score = pl_.score;
    level_song();
    obj(0).x = x & ~7;
    obj(0).y = y;
    set_origin();
    mark_all_cells();
    obj(0).state = kBegin;
    obj(0).statecount = 0;
}

// ---- Per-tick update and drawing ---------------------------------------------------------------

void Game::update_background() {
    // These blocks add objects or open floors. A recorded demo expects them to rest outside the original view.
    const auto has_effects = [](int code) { return code == 0x15F || code == 0x160 || code == 0x21 || code == 0x81; };
    const int view_left = view_.ox >> 4;
    const int view_right = view_left + kViewColumns;
    const int left = gamevp_.ox >> 4;
    const int top = gamevp_.oy >> 4;
    const int right = std::min(left + scrnxs_, 0x7F);
    const int bottom = std::min(top + scrnys_, 0x3F);
    for (int x = left; x <= right; ++x) {
        const bool only_shown = recorded_ && (x < view_left || x > view_right);
        for (int y = top; y <= bottom; ++y) {
            if ((cell_flags(x, y) & 0x20) != 0 && ((only_shown && has_effects(cell_code(x, y))) || block(x, y, kUpdate) != 0)) {
                mark_cell(x, y);
            }
        }
    }
}

void Game::update_objects(bool active) {
    // The original margin covers a 16:9 picture. A wider one also moves what it shows.
    const int active_left = std::min(view_.ox - 0x60, seen().ox);
    const int active_right = std::max(view_.ox + view_.xl + 0x60, seen().ox + seen().xl);
    numscrnobjs_ = 1;
    scrnobjs_[0] = 0;
    for (int i = 1; i < numobjs_ && numscrnobjs_ < kMaximumOnScreen; ++i) {
        Object& o = obj(i);
        if (active_left <= o.x + o.xl && o.x <= active_right && view_.oy - 0x30 <= o.y + o.yl && o.y <= view_.oy + view_.yl + 0x30) {
            scrnobjs_[static_cast<std::size_t>(numscrnobjs_++)] = i;
            o.flags &= static_cast<std::uint16_t>(~(screen_.draw_page() << 14));
        }
    }
    scrollxd_ = 0;
    scrollyd_ = 0;
    for (int slot = 0; slot < numscrnobjs_; ++slot) {
        const int n = scrnobjs_[static_cast<std::size_t>(slot)];
        Object& o = obj(n);
        const int x = o.x;
        const int y = o.y;
        const int xl = o.xl;
        const int yl = o.yl;
        if (!active) {
            o.flags |= kDirty;
        } else {
            if (o.zaphold > 0) {
                --o.zaphold;
            }
            if (send(n, kUpdate, 0) != 0) {
                o.flags |= kDirty;
            }
        }
        if ((kind_of(o).flags & kTouches) != 0) {
            // The original also tests the slot after the last one, which holds a stale index.
            for (int other_slot = 0; other_slot <= numscrnobjs_; ++other_slot) {
                const int m = scrnobjs_[static_cast<std::size_t>(other_slot)];
                Object& other = obj(m);
                if (m != n && other.x < o.x + o.xl && o.x < other.x + other.xl && other.y < o.y + o.yl && o.y < other.y + other.yl) {
                    send(n, kTouch, m);
                    o.flags |= kDirty;
                    send(m, kTouch, n);
                    other.flags |= kDirty;
                }
            }
        }
        if ((o.flags & kDirty) != 0) {
            for (int row = y >> 4; row < (y + yl + 15) >> 4; ++row) {
                for (int column = x >> 4; column < (x + xl + 15) >> 4; ++column) {
                    mark_cell(column, row);
                }
            }
        }
    }
    const auto follow_cells = [this](Object& o) {
        for (int row = o.y >> 4; row < (o.yl + o.y + 15) >> 4; ++row) {
            for (int column = o.x >> 4; column < (o.xl + o.x + 15) >> 4; ++column) {
                if ((cell(column, row) & kDirty) != 0) {
                    o.flags |= kDirty;
                }
            }
        }
    };
    for (int slot = 0; slot < numscrnobjs_; ++slot) {
        follow_cells(obj(scrnobjs_[static_cast<std::size_t>(slot)]));
    }
    for (int i = 1; margin_ != 0 && i < numobjs_; ++i) { // at rest in a demo, but shown
        if (is_shown(obj(i))) {
            follow_cells(obj(i));
        }
    }
}

void Game::set_origin() {
    view_.ox = std::clamp((obj(0).x - kViewColumns * 8) & ~7, 0, (0x80 - kViewColumns) * 16);
    view_.oy = std::clamp(obj(0).y + 16 - scrnys_ * 8, 0, (0x41 - scrnys_) * 16);
    gamevp_.ox = picture_origin(view_.ox);
    gamevp_.oy = view_.oy;
    oldscrollxd_ = 0;
    oldscrollyd_ = 0;
    oldmovex_ = 0;
    oldmovey_ = 0;
}

// A wide picture has the original view in its middle, except at both ends of the board.
int Game::picture_origin(int view_x) const {
    return std::clamp(view_x - margin_, 0, (0x80 - scrnxs_) * 16);
}

// Moves the picture of the hidden page and marks the uncovered cells for both pages.
void Game::scroll_paged(int dx, int dy) {
    screen_.scroll(gamevp_, -dx, -dy);
    gamevp_.ox += dx;
    gamevp_.oy += dy;
    const int left = gamevp_.ox / 16;
    const int top = gamevp_.oy / 16;
    if (dx != 0) {
        const int right = gamevp_.ox + gamevp_.xl;
        const int first = dx > 0 ? (right - dx) / 16 : left;
        const int last = dx > 0 ? std::min((right - 1) / 16, 0x7F) : left;
        for (int x = first; x <= last; ++x) {
            for (int row = 0; row <= scrnys_; ++row) {
                mark_cell(x, std::min(top + row, 0x3F));
            }
        }
    }
    if (dy != 0) {
        const int bottom = gamevp_.oy + gamevp_.yl;
        const int first = dy > 0 ? (bottom - dy) / 16 : top;
        const int last = dy > 0 ? std::min((bottom - 1) / 16, 0x3F) : (gamevp_.oy - dy - 1) / 16;
        for (int y = first; y <= last; ++y) {
            for (int column = 0; column <= scrnxs_; ++column) {
                mark_cell(std::min(left + column, 0x7F), y);
            }
        }
    }
}

void Game::refresh(bool paged) {
    const int right = (gamevp_.ox >> 4) + scrnxs_;
    const int bottom = (gamevp_.oy >> 4) + scrnys_;
    if (!paged) {
        // Whole board, one page: columns from right to left, objects with their own column.
        if (statmodflg_ != 0) {
            draw_stats();
            statmodflg_ = 0;
        }
        constexpr std::size_t kPerColumn = 20;
        const int left = std::max((gamevp_.ox >> 4) - 2, 0);
        const int top = std::max((gamevp_.oy >> 4) - 2, 0);
        std::array<std::vector<int>, Board::kColumns> columns;
        for (int n = 0; n < numobjs_; ++n) {
            Object& o = obj(n);
            if ((o.flags & kDirty) != 0) {
                const int column = std::max(o.x >> 4, left);
                if (column < Board::kColumns && columns[static_cast<std::size_t>(column)].size() < kPerColumn) {
                    columns[static_cast<std::size_t>(column)].push_back(n);
                }
                o.flags &= 0x3FFF;
            }
        }
        for (int x = right - 1; x >= left; --x) {
            for (int y = bottom - 1; y >= top; --y) {
                if ((cell(x, y) & 0x8000) != 0) {
                    draw_cell(x, y);
                    set_cell(x, y, cell(x, y) & 0x3FFF);
                }
            }
            if (x < Board::kColumns) {
                for (const int n : columns[static_cast<std::size_t>(x)]) {
                    send(n, kDraw, 0);
                }
            }
        }
    } else {
        const int page_bit = (screen_.draw_page() + 1) << 14;
        if (statmodflg_ != 0) {
            draw_stats();
            statmodflg_ &= page_bit;
        }
        if (scrollxd_ + oldscrollxd_ != 0 || scrollyd_ + oldscrollyd_ != 0) { // the condition of the original
            view_.ox += scrollxd_;
            view_.oy += scrollyd_;
        }
        oldscrollxd_ = scrollxd_;
        oldscrollyd_ = scrollyd_;
        const int movex = picture_origin(view_.ox) - gamevp_.ox;
        const int movey = view_.oy - gamevp_.oy;
        const int dx = movex + oldmovex_;
        const int dy = movey + oldmovey_;
        if (dx != 0 || dy != 0) { // the hidden page is two frames old
            gamevp_.ox -= oldmovex_;
            gamevp_.oy -= oldmovey_;
            scroll_paged(dx, dy);
        } else {
            gamevp_.ox += movex;
            gamevp_.oy += movey;
        }
        oldmovex_ = movex;
        oldmovey_ = movey;
        const int last_x = std::min((gamevp_.ox >> 4) + scrnxs_, 0x7F);
        const int last_y = std::min((gamevp_.oy >> 4) + scrnys_ - 1, 0x3F);
        const int left = std::max((gamevp_.ox >> 4) - 2, 0);
        const int top = std::max((gamevp_.oy >> 4) - 2, 0);
        for (int x = last_x; x >= left; --x) {
            for (int y = last_y; y >= top; --y) {
                if ((cell(x, y) & kDirty) != 0) {
                    draw_cell(x, y);
                    set_cell(x, y, cell(x, y) & ~page_bit);
                }
            }
        }
        for (int n = numobjs_ - 1; n >= 0; --n) {
            if ((obj(n).flags & kDirty) != 0) {
                send(n, kDraw, 0);
                obj(n).flags &= static_cast<std::uint16_t>(~page_bit);
            }
        }
        page_flip();
    }
    if (pl_.ouched != 0) {
        pl_.ouched = 0;
        statmodflg_ |= kDirty;
    }
}

void Game::draw_board() {
    mark_all_cells();
    update_objects(false);
    statmodflg_ = 0;
    refresh(false);
}

void Game::redraw_everything() {
    mark_all_cells();
    statmodflg_ |= kDirty;
}

// Draws the same moment again. Unlike draw_board, it does not let objects touch each other.
void Game::redraw_picture() {
    mark_all_cells();
    for (int i = 0; i < numobjs_; ++i) {
        Object& o = obj(i);
        o.flags = static_cast<std::uint16_t>(is_shown(o) ? o.flags | kDirty : o.flags & ~kDirty);
    }
    refresh(false);
}

} // namespace jill
