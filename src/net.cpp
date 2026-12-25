/* Of the port, not of the original: races over the network.

   A race comes out the same on every computer if it starts with the same random number, the same settings and the same cars, and each step has the same
   length and the same input: replays count on it too. So only the pads travel. Every computer says for each step what its player does, a few steps
   ahead. The host collects that, and a step is run when all is known about it. Each computer runs all cars and all cameras, but draws its own view only.

   Everything is sent again until the other side has it: a packet of the host has the whole lobby and all steps that a player lacks, one of a player
   all pads that the host lacks. So it does not matter if some get lost. The state of the cars is compared now and then.

   Whoever leaves the race is driven by the computer from a step on that the host decides, so it is the same step for all. */
#include <SDL3/SDL.h>
#include <map>
#include <math.h>
#include <string.h>
#include <string>
#include <vector>
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
uint32_t stateHash(FILE *details);
extern uint32_t portRandState;
}
#include "race.h"
#include "input.h"
#include "menu.h"
#include "dd.h"
#include "options.h"
#include "replay.h"
#include "net.h"
#include "udp.h"

#define MAGIC 0x4e525748        /* HWRN */
#define VERSION 1               /* to be raised when packets change, or how the cars drive */
#define PACKET_MAX 1400
#define STEPS_FULL 1050         /* a packet of this size gets no more steps */
#define PADS_MAX 64             /* in a packet */
#define AHEAD_MAX 400           /* pads of a player that the host keeps for later */
#define STEP_TIME 4096
#define STEP_MS 25
#define LOBBY_MS 100            /* between packets */
#define SEARCH_MS 1000
#define GAME_MS 3500            /* a game that is not heard of for so long is taken from the list */
#define SILENT_MS 10000         /* a player that is not heard of for so long is gone */
#define LOADING_MS 60000        /* .. while the race is loaded */
#define JOIN_MS 8000
#define HASH_STEPS 64
#define DELAY_MIN 2
#define DELAY_MAX 15
#define DELAY_STEPS 400         /* how often the host looks if it can be shorter */
#define STALL_MS 40             /* to wait for a player for so long makes the delay longer */
#define TRIES 3

enum { PACKET_SEARCH = 1, PACKET_GAME, PACKET_PLAYER, PACKET_HOST, PACKET_NO, PACKET_BYE };
enum { NO_VERSION, NO_FULL, NO_RUNNING };
enum { END_NORMAL, END_DIFFERENT };     /* of a race */

typedef struct {
    short x;
    uint16_t buttons;
} NetPad;

typedef struct {
    NetPad pads[PLAYERS];
    int gone;                   /* a bit for each player */
} Step;

/* Of the host, for each player. */
typedef struct {
    bool used;
    uint32_t id;
    UdpAddress address;
    std::string name;
    int kinds;                  /* that can be chosen, a bit for each */
    int wish, wishNumber;
    int kind;
    uint64_t heard;
    float ping;
    int race;                   /* the last one it knows of */
    bool racing, away;          /* away: still looks at the result */
    uint32_t ack;               /* steps that it has */
    int delay;
    float stall;
} Peer;

/* The race: the same for all but the last part. */
typedef struct {
    int number;
    uint32_t seed;
    int fixes, oneLap, world, level, mode, opponents, count;
    int slots[PLAYERS];         /* of the lobby, by the number of the player in the race */
    int kinds[PLAYERS];
    Tables tables;

    std::vector<Step> steps;    /* those that are known */
    std::vector<NetPad> pads[PLAYERS];  /* by step; a player only knows its own */
    bool left[PLAYERS];
    std::map<uint32_t, uint32_t> hashes;
} Race;

std::string netMessage;

static int state = NET_OFF;
static bool hosting;
static NetLobby lobby;
static std::vector<NetGame> games;
static std::vector<uint64_t> gameTimes;
static uint32_t searchId;
static uint64_t sent;           /* the time of the last packets */
static bool sendNow;

static Peer peers[PLAYERS];
static int raceNumber, raceEnd;

/* Of a player. */
static UdpAddress hostAddress;
static uint32_t myId;
static uint64_t hostHeard, joinBegan;
static uint32_t hostTime;       /* of its clock, sent back to measure the way */
static int myWish, myWishNumber;
static uint32_t padAck;         /* pads that the host has */
static uint32_t hashStep, hashValue;

static Race race;
static bool starting, racing;   /* racing: from netRaceInit to netRaceExit */
static bool inRace;             /* and still a part of it for the others */
static bool aborted;
static bool someoneGone;
static int me;                  /* the number in the race */
static int view;                /* a car */
static uint32_t stepNumber;
static int gone;                /* in the current step */
static int delay = DELAY_MIN;
static uint32_t marginLeast, marginStep;
static uint64_t waitBegan, waitBefore, waitDrawn;

static Settings savedSettings;
static int savedFixes;
static bool savedOneLap;
static Tables savedTables;

/* ---- packets ---- */

class Writer {
public:
    explicit Writer(int type)
    {
        U32(MAGIC);
        U8(VERSION);
        U8(type);
    }
    void U8(int value)
    {
        bytes.push_back((uint8_t)(value & 0xff));
    }
    void U16(int value)
    {
        U8(value);
        U8(value >> 8);
    }
    void U32(uint32_t value)
    {
        U16((int)(value & 0xffff));
        U16((int)(value >> 16));
    }
    void Text(const std::string &text)
    {
        size_t size = SDL_min(text.size(), (size_t)255);

        U8((int)size);
        bytes.insert(bytes.end(), text.begin(), text.begin() + (std::ptrdiff_t)size);
    }
    void Send(const UdpAddress &to)
    {
        udpSend(to, bytes.data(), bytes.size());
    }

    std::vector<uint8_t> bytes;
};

/* Nothing in a packet is trusted. After the end there are only zeros, and ok is false. */
class Reader {
public:
    Reader(const uint8_t *newData, int newSize) : ok(true), data(newData), size(newSize), at(0)
    {
    }
    int U8()
    {
        if (at >= size) {
            ok = false;
            return 0;
        }
        return data[at++];
    }
    int U16()
    {
        int low = U8();

        return low | U8() << 8;
    }
    uint32_t U32()
    {
        uint32_t low = (uint32_t)U16();

        return low | (uint32_t)U16() << 16;
    }
    int Number(int most)        /* 0 to most */
    {
        int value = U8();

        ok = ok && value <= most;
        return ok ? value : 0;
    }
    std::string Text()
    {
        int length = U8();
        std::string text;

        while (length-- > 0 && ok)
            text += (char)U8();
        return ok ? netName(text) : "";
    }

    bool ok;

private:
    const uint8_t *data;
    int size, at;
};

/* The letters that SDL_RenderDebugText has. */
std::string netName(const std::string &name)
{
    const char *at = name.c_str();
    size_t left = name.size();
    std::string clean;
    int count = 0;

    while (left && count < NET_NAME) {
        Uint32 letter = SDL_StepUTF8(&at, &left);
        char text[5];

        if (!letter)
            break;
        if (letter < 32 || (letter > 126 && letter < 161) || letter > 255)
            continue;
        *SDL_UCS4ToUTF8(letter, text) = 0;
        clean += text;
        count++;
    }
    clean.erase(0, clean.find_first_not_of(' '));
    clean.erase(clean.find_last_not_of(' ') + 1);
    return clean;
}

static std::string nameOf(int slot, const std::string &name)
{
    return name.empty() ? "Player " + std::to_string(slot + 1) : name;
}

static uint32_t newId(void)
{
    uint32_t id = SDL_rand_bits() ^ (uint32_t)SDL_GetPerformanceCounter();

    return id ? id : 1;
}

/* ---- the lobby ---- */

int netState(void)
{
    return state;
}

bool netOn(void)
{
    return state == NET_JOIN || state == NET_LOBBY || racing;
}

bool netHosting(void)
{
    return hosting;
}

const NetLobby &netLobby(void)
{
    return lobby;
}

const std::vector<NetGame> &netGames(void)
{
    return games;
}

static int kindsOpen(void)
{
    int i, kinds = 0;

    for (i = 0; i < KINDS; i++)
        if (cheats.allCars || !prizeLocked((short)i))
            kinds |= 1 << i;
    return kinds;
}

static bool kindTaken(int kind, int slot)
{
    int i;

    for (i = 0; i < PLAYERS; i++)
        if (i != slot && lobby.players[i].used && lobby.players[i].kind == kind)
            return true;
    return false;
}

/* Two players can not have the same car: the game has a single model of each. */
static int kindFor(int slot, int wish, int kinds)
{
    int i;

    if (wish >= 0 && wish < KINDS && !kindTaken(wish, slot))
        return wish;
    for (i = 0; i < KINDS; i++)
        if (kinds & 1 << i && !kindTaken(i, slot))
            return i;
    for (i = 0; kindTaken(i, slot); i++)        /* there are more cars than players */
        ;
    return i;
}

static bool peerRacing(int slot)
{
    const Peer &p = peers[slot];

    return slot == 0 ? inRace : p.race != raceNumber || p.racing;
}

/* What the host knows, for its own page and to be sent. */
static void lobbyFill(void)
{
    int i;

    for (i = 0; i < PLAYERS; i++) {
        NetPlayer &p = lobby.players[i];

        p.used = peers[i].used;
        if (!p.used)
            continue;
        p.name = nameOf(i, peers[i].name);
        p.kind = peers[i].kind;
        p.ping = (int)(peers[i].ping + 0.5f);
        p.racing = (lobby.running && peerRacing(i)) || (i ? peers[i].away : racing);
    }
    lobby.slot = 0;
}

void netSearch(void)
{
    if (state == NET_SEARCH)
        return;
    netClose();
    if (!udpOpen(0)) {
        netMessage = "There is no network.";
        return;
    }
    state = NET_SEARCH;
    searchId = newId();
    sent = 0;
}

void netHost(void)
{
    netClose();
    netMessage.clear();
    if (!udpOpen(options.port)) {
        netMessage = "Port " + std::to_string(options.port) + " is in use. Is another game open?";
        return;
    }
    state = NET_LOBBY;
    hosting = true;
    lobby = NetLobby();
    lobby.world = SDL_clamp(settings.world, 0, 2);
    lobby.level = SDL_clamp(settings.gameLevel, 0, 2);
    lobby.mode = 1;
    lobby.opponents = options.opponents;
    lobby.tries = TRIES;
    for (Peer &p : peers)
        p = Peer();
    peers[0].used = true;
    peers[0].id = newId();
    peers[0].name = netName(options.name);
    peers[0].kind = settings.controls[0].kind;
    raceNumber = SDL_rand(30000) + 1;
    raceEnd = END_NORMAL;
    lobbyFill();
}

void netJoin(const char *address)
{
    netClose();
    netMessage.clear();
    if (!udpOpen(0)) {
        netMessage = "There is no network.";
        return;
    }
    if (!udpFind(address, options.port, &hostAddress)) {
        udpClose();
        netMessage = "This address was not found.";
        return;
    }
    state = NET_JOIN;
    lobby = NetLobby();
    myId = newId();
    myWish = settings.controls[0].kind;
    myWishNumber = 1;
    joinBegan = hostHeard = SDL_GetTicks();
    hostTime = 0;
    sent = 0;
    race = Race();
}

static void byeSend(const UdpAddress &to, uint32_t id)
{
    Writer packet(PACKET_BYE);
    int i;

    packet.U32(id);
    for (i = 0; i < 3; i++)     /* nobody asks for it again */
        packet.Send(to);
}

void netClose(void)
{
    if (state == NET_LOBBY || state == NET_JOIN) {
        if (hosting) {
            for (int i = 1; i < PLAYERS; i++)
                if (peers[i].used)
                    byeSend(peers[i].address, peers[i].id);
        } else
            byeSend(hostAddress, myId);
    }
    udpClose();
    state = NET_OFF;
    hosting = false;
    starting = false;
    inRace = false;
    aborted = racing;
    games.clear();
    gameTimes.clear();
}

static void lost(const char *why)
{
    netClose();
    netMessage = why;
}

void netKindStep(int way)
{
    int i, kind = lobby.players[lobby.slot].kind, kinds = kindsOpen();

    if (state != NET_LOBBY || lobby.running)
        return;
    for (i = 0; i < KINDS; i++) {
        kind = (kind + way + KINDS) % KINDS;
        if (kinds & 1 << kind && !kindTaken(kind, lobby.slot))
            break;
    }
    if (i == KINDS)
        return;
    if (hosting)
        peers[0].kind = kind;
    else {
        myWish = kind;
        myWishNumber = (myWishNumber + 1) & 0xff;
    }
    lobby.players[lobby.slot].kind = kind;
    sendNow = true;
}

static void cupReset(void)
{
    lobby.tries = TRIES;
    if (lobby.mode == 0)
        lobby.world = 0;
}

static bool canSet(void)
{
    return hosting && !lobby.running;
}

void netLevelStep(int way)
{
    int count = cheats.allDifficulties ? 3 : SDL_clamp(settings.levelsOpen, 0, 2) + 1;

    if (!canSet())
        return;
    lobby.level = (lobby.level + way + count) % count;
    cupReset();
}

void netWorldStep(int way)
{
    if (canSet() && lobby.mode)
        lobby.world = (lobby.world + way + 3) % 3;
}

void netModeStep(int way)
{
    if (!canSet())
        return;
    lobby.mode = (lobby.mode + way + 3) % 3;
    cupReset();
}

void netOpponentsStep(int way)
{
    if (canSet())
        lobby.opponents = (lobby.opponents + way + 4) % 4;
}

/* ---- the race, on the host ---- */

static int peerCount(void)
{
    int i, count = 0;

    for (i = 0; i < PLAYERS; i++)
        count += peers[i].used;
    return count;
}

int netMissing(void)
{
    int i;

    if (peerCount() < 2)
        return 1;
    for (i = 1; i < PLAYERS; i++)
        if (peers[i].used && peers[i].away)
            return 2;
    return lobby.running || racing ? 2 : 0;
}

static void raceBegin(void)
{
    starting = true;
    inRace = true;
    aborted = false;
    someoneGone = false;
    stepNumber = 0;
    gone = 0;
    padAck = 0;
    hashStep = hashValue = 0;
    marginLeast = DELAY_MAX;
    marginStep = 0;
    waitBegan = 0;
}

void netStart(void)
{
    int i;

    if (!hosting || netMissing())
        return;
    race = Race();
    raceNumber = raceNumber % 60000 + 1;
    race.number = raceNumber;
    race.seed = newId();
    race.fixes = fixBugs != 0;
    race.oneLap = cheats.oneLap;
    race.world = lobby.world;
    race.level = lobby.level;
    race.mode = lobby.mode;
    race.opponents = lobby.opponents;
    tablesGet(&race.tables);
    for (i = 0; i < PLAYERS; i++) {
        Peer &p = peers[i];

        if (!p.used)
            continue;
        race.slots[race.count] = i;
        race.kinds[race.count++] = p.kind;
        p.ack = 0;
        p.stall = 0;
        p.delay = i ? SDL_clamp((int)ceilf(p.ping / STEP_MS) + 1, DELAY_MIN, DELAY_MAX) : DELAY_MIN;
    }
    me = 0;
    delay = peers[0].delay;
    lobby.running = true;
    raceEnd = END_NORMAL;
    raceBegin();
    lobbyFill();
    sendNow = true;
}

/* Everything that all players have said by now goes into steps. */
static void stepsMake(void)
{
    if (!hosting || !lobby.running)
        return;
    for (;;) {
        size_t number = race.steps.size();
        Step step = Step();
        int i, there = 0;

        for (i = 0; i < race.count; i++) {
            const Peer &p = peers[race.slots[i]];

            race.left[i] = race.left[i] || !p.used || (race.slots[i] ? p.race == raceNumber && !p.racing : !inRace);
            if (race.left[i])
                step.gone |= 1 << i;
            else if (race.pads[i].size() <= number)
                return;
            else {
                step.pads[i] = race.pads[i][number];
                there++;
            }
        }
        if (!there)
            return;
        race.steps.push_back(step);
        sendNow = true;
    }
}

static void hashCheck(uint32_t step, uint32_t hash)
{
    auto found = race.hashes.find(step);

    if (found == race.hashes.end()) {
        if (race.hashes.size() > 1000)
            race.hashes.erase(race.hashes.begin());
        race.hashes[step] = hash;
    } else if (found->second != hash && raceEnd == END_NORMAL) {
        char text[40];

        SDL_snprintf(text, sizeof(text), "at step %u", (unsigned)step);
        portLog("Network: the race is not the same on all computers", text);
        raceEnd = END_DIFFERENT;
    }
}

static const char *endText(int end)
{
    return end == END_DIFFERENT ? "The race went out of sync, so it was stopped." : "The host stopped the race.";
}

static void raceCheck(void)
{
    int i;

    if (!lobby.running)
        return;
    stepsMake();
    if (raceEnd != END_NORMAL) {
        aborted = aborted || inRace;
        inRace = false;
        lobby.running = false;
        netMessage = endText(raceEnd);
        sendNow = true;
        return;
    }
    for (i = 0; i < race.count; i++)
        if (peers[race.slots[i]].used && peerRacing(race.slots[i]))
            return;
    lobby.running = false;
    sendNow = true;
}

/* ---- packets of the host ---- */

static void hostSend(int slot)
{
    const Peer &p = peers[slot];
    Writer packet(PACKET_HOST);
    const Step nothing = Step();
    const Step *before = &nothing;
    int i, player = -1;
    size_t at, count;

    packet.U32(p.id);
    packet.U32((uint32_t)SDL_GetTicks());
    packet.U8(slot);
    for (i = 0; i < PLAYERS; i++) {
        const NetPlayer &q = lobby.players[i];

        packet.U8(q.used);
        if (!q.used)
            continue;
        packet.Text(q.name);
        packet.U8(q.kind);
        packet.U16(SDL_min(q.ping, 9999));
        packet.U8(q.racing);
    }
    packet.U8(p.wishNumber);
    packet.U8(lobby.world);
    packet.U8(lobby.level);
    packet.U8(lobby.mode);
    packet.U8(lobby.opponents);
    packet.U8(lobby.tries);
    packet.U16(raceNumber);
    packet.U8(raceEnd);
    for (i = 0; i < race.count; i++)
        if (race.slots[i] == slot)
            player = i;
    packet.U8(lobby.running && player >= 0);
    if (lobby.running && player >= 0) {
        packet.U8(p.race != raceNumber);
        if (p.race != raceNumber) {
            uint32_t table[sizeof(Tables) / 4];

            packet.U32(race.seed);
            packet.U8(race.fixes);
            packet.U8(race.oneLap);
            packet.U8(player);
            packet.U8(race.count);
            for (i = 0; i < race.count; i++) {
                packet.U8(race.slots[i]);
                packet.U8(race.kinds[i]);
            }
            memcpy(table, &race.tables, sizeof(table));
            for (uint32_t number : table)
                packet.U32(number);
        }
        packet.U8(p.delay);
        packet.U32((uint32_t)race.pads[player].size());
        packet.U32(p.ack);
        at = packet.bytes.size();
        packet.U8(0);
        for (count = 0; p.ack + count < race.steps.size() && count < 255 && packet.bytes.size() < STEPS_FULL; count++) {
            const Step &step = race.steps[p.ack + count];
            int changed = 0;

            for (i = 0; i < PLAYERS; i++)
                if (step.pads[i].x != before->pads[i].x || step.pads[i].buttons != before->pads[i].buttons)
                    changed |= 1 << i;
            packet.U8(changed | step.gone << 4);
            for (i = 0; i < PLAYERS; i++) {
                if (changed & 1 << i) {
                    packet.U16(step.pads[i].x);
                    packet.U16(step.pads[i].buttons);
                }
            }
            before = &step;
        }
        packet.bytes[at] = (uint8_t)count;
    }
    packet.Send(p.address);
}

static void noSend(const UdpAddress &to, uint32_t id, int why)
{
    Writer packet(PACKET_NO);

    packet.U32(id);
    packet.U8(why);
    packet.Send(to);
}

static void playerRead(const UdpAddress &from, Reader &packet)
{
    uint32_t id = packet.U32(), time, ack, first, step, hash;
    std::string name = packet.Text();
    int kinds = packet.U8(), wish = packet.U8(), wishNumber = packet.U8(), age, number, slot, i, count, player = -1;
    int where;
    bool isNew;
    NetPad pads[PADS_MAX];

    time = packet.U32();
    age = packet.U16();
    number = packet.U16();
    where = packet.U8();
    ack = packet.U32();
    step = packet.U32();
    hash = packet.U32();
    first = packet.U32();
    count = packet.Number(PADS_MAX);
    for (i = 0; i < count; i++) {
        pads[i].x = (short)packet.U16();
        pads[i].buttons = (uint16_t)packet.U16();
    }
    if (!packet.ok || !id)
        return;
    for (slot = 1; slot < PLAYERS && !(peers[slot].used && peers[slot].id == id); slot++)
        ;
    isNew = slot == PLAYERS;
    if (isNew) {
        if (lobby.running) {
            noSend(from, id, NO_RUNNING);
            return;
        }
        for (slot = 1; slot < PLAYERS && peers[slot].used; slot++)
            ;
        if (slot == PLAYERS) {
            noSend(from, id, NO_FULL);
            return;
        }
        peers[slot] = Peer();
        peers[slot].used = true;
        peers[slot].id = id;
        peers[slot].wishNumber = -1;
        peers[slot].delay = DELAY_MIN;
        peers[slot].race = raceNumber;
    }
    Peer &p = peers[slot];

    p.address = from;           /* a router can change it */
    p.heard = SDL_GetTicks();
    p.name = name;
    p.kinds = kinds;
    p.away = where != 0;
    if (time) {
        float ping = (float)((int)((uint32_t)p.heard - time) - age);

        if (ping >= 0 && ping < 5000)
            p.ping = p.ping > 0 ? p.ping * 0.9f + ping * 0.1f : ping;
    }
    if (wishNumber != p.wishNumber && !lobby.running) {
        p.wishNumber = wishNumber;
        p.kind = kindFor(slot, wish, kinds);
    }
    if (lobby.running && number == raceNumber) {
        p.race = number;
        p.racing = (where & 1) != 0;
        for (i = 0; i < race.count; i++)
            if (race.slots[i] == slot)
                player = i;
        if (player >= 0) {
            std::vector<NetPad> &known = race.pads[player];

            if (ack > p.ack && ack <= race.steps.size())
                p.ack = ack;
            for (i = 0; i < count; i++)
                if (first + (uint32_t)i == known.size() && known.size() < race.steps.size() + AHEAD_MAX)
                    known.push_back(pads[i]);
            if (step)
                hashCheck(step, hash);
        }
    }
    lobbyFill();
    stepsMake();
}

static void gameSend(const UdpAddress &to, uint32_t id)
{
    Writer packet(PACKET_GAME);

    packet.U32(id);
    packet.Text(lobby.players[0].name);
    packet.U8(peerCount());
    packet.U8(lobby.running);
    packet.U32(peers[0].id);
    packet.Send(to);
}

static void peersCheck(void)
{
    uint64_t now = SDL_GetTicks();
    int i;

    for (i = 1; i < PLAYERS; i++) {
        Peer &p = peers[i];
        bool loading = lobby.running && race.steps.empty();

        if (p.used && now - p.heard > (loading ? LOADING_MS : SILENT_MS)) {
            byeSend(p.address, p.id);
            p.used = false;
        }
    }
    lobbyFill();
}

/* ---- packets of a player ---- */

static void playerSend(void)
{
    Writer packet(PACKET_PLAYER);
    const std::vector<NetPad> &pads = race.pads[me];
    size_t i, count = 0;

    packet.U32(myId);
    packet.Text(netName(options.name));
    packet.U8(kindsOpen());
    packet.U8(myWish);
    packet.U8(myWishNumber);
    packet.U32(hostTime);
    packet.U16((int)SDL_min(SDL_GetTicks() - hostHeard, (uint64_t)60000));
    packet.U16(race.number);
    packet.U8(inRace | racing << 1);
    packet.U32((uint32_t)race.steps.size());
    packet.U32(hashStep);
    packet.U32(hashValue);
    packet.U32(padAck);
    if (padAck < pads.size())
        count = SDL_min(pads.size() - padAck, (size_t)PADS_MAX);
    packet.U8((int)count);
    for (i = 0; i < count; i++) {
        packet.U16(pads[padAck + i].x);
        packet.U16(pads[padAck + i].buttons);
    }
    packet.Send(hostAddress);
}

/* False if there is something wrong with it. */
static bool raceRead(Reader &packet, Race *r, int *player)
{
    uint32_t table[sizeof(Tables) / 4];
    int i, j;

    r->seed = packet.U32();
    r->fixes = packet.U8() != 0;
    r->oneLap = packet.U8() != 0;
    *player = packet.Number(PLAYERS - 1);
    r->count = packet.Number(PLAYERS);
    for (i = 0; i < r->count; i++) {
        r->slots[i] = packet.Number(PLAYERS - 1);
        r->kinds[i] = packet.Number(KINDS - 1);
        for (j = 0; j < i; j++)
            if (r->kinds[i] == r->kinds[j] || r->slots[i] == r->slots[j])
                return false;
    }
    for (uint32_t &number : table)
        number = packet.U32();
    memcpy(&r->tables, table, sizeof(table));
    return packet.ok && r->count >= 2 && *player < r->count && tablesUsable(&r->tables);
}

static void hostRead(const UdpAddress &from, Reader &packet)
{
    NetLobby l = NetLobby();
    uint32_t time, ack = 0, first = 0;
    int i, j, wishNumber, number, end, count = 0, newDelay = delay, player = me;
    bool ours, news = false;
    Race r = Race();
    std::vector<Step> steps;
    Step step = Step();

    if (!udpSame(from, hostAddress) || packet.U32() != myId || (state != NET_JOIN && state != NET_LOBBY))
        return;
    time = packet.U32();
    l.slot = packet.Number(PLAYERS - 1);
    for (i = 0; i < PLAYERS; i++) {
        NetPlayer &p = l.players[i];

        p.used = packet.U8() != 0;
        if (!p.used)
            continue;
        p.name = nameOf(i, packet.Text());
        p.kind = packet.Number(KINDS - 1);
        p.ping = packet.U16();
        p.racing = packet.U8() != 0;
    }
    wishNumber = packet.U8();
    l.world = packet.Number(2);
    l.level = packet.Number(2);
    l.mode = packet.Number(2);
    l.opponents = packet.Number(3);
    l.tries = packet.Number(TRIES);
    number = packet.U16();
    end = packet.U8();
    ours = packet.U8() != 0;
    if (ours) {
        news = packet.U8() != 0;
        if (news && !raceRead(packet, &r, &player))
            return;
        newDelay = packet.U8();
        newDelay = SDL_clamp(newDelay, DELAY_MIN, DELAY_MAX);
        ack = packet.U32();
        first = packet.U32();
        count = packet.U8();
        for (i = 0; i < count; i++) {
            int changed = packet.U8();

            step.gone = changed >> 4;
            for (j = 0; j < PLAYERS; j++) {
                if (changed & 1 << j) {
                    step.pads[j].x = (short)packet.U16();
                    step.pads[j].buttons = (uint16_t)packet.U16();
                }
            }
            steps.push_back(step);
        }
    }
    if (!packet.ok || !l.players[l.slot].used)
        return;
    hostHeard = SDL_GetTicks();
    hostTime = time;
    l.running = ours;
    if (wishNumber != myWishNumber && !ours)
        l.players[l.slot].kind = myWish;        /* it has not heard of it yet */
    lobby = l;
    if (state == NET_JOIN)
        netMessage.clear();
    state = NET_LOBBY;
    if (ours && news && number != race.number && !racing) {
        r.number = number;
        r.world = l.world;
        r.level = l.level;
        r.mode = l.mode;
        r.opponents = l.opponents;
        race = r;
        me = player;
        delay = newDelay;
        raceBegin();
        sendNow = true;
    } else if (ours && number == race.number) {
        delay = newDelay;
        if (ack > padAck && ack <= race.pads[me].size())
            padAck = ack;
        for (i = 0; i < count; i++)
            if (first + (uint32_t)i == race.steps.size())
                race.steps.push_back(steps[i]);
        if (count)
            sendNow = true;
    } else if (inRace && !ours) {
        inRace = false;
        starting = false;
        aborted = racing;
        netMessage = endText(end);
    }
}

static void noRead(const UdpAddress &from, Reader &packet)
{
    int why;

    if (state != NET_JOIN || !udpSame(from, hostAddress) || packet.U32() != myId)
        return;
    why = packet.U8();
    if (!packet.ok)
        return;
    if (why == NO_RUNNING) {
        netMessage = "A race is running. You can join when it is over.";
        joinBegan = SDL_GetTicks();
    } else
        lost(why == NO_FULL ? "This game is full." : "The host has another version of the game.");
}

static void gameRead(const UdpAddress &from, Reader &packet, bool other)
{
    NetGame game;
    size_t i;

    if (state != NET_SEARCH || packet.U32() != searchId || !packet.ok)
        return;
    game.address = udpText(from);
    game.other = other;
    game.name = other ? "" : packet.Text();
    game.players = other ? 0 : packet.Number(PLAYERS);
    game.running = !other && packet.U8() != 0;
    game.id = other ? 0 : packet.U32();
    if (!packet.ok)
        return;
    if (game.name.empty())
        game.name = game.address;
    for (i = 0; i < games.size() && games[i].address != game.address && !(game.id && games[i].id == game.id); i++)
        ;
    if (i == games.size()) {
        if (games.size() >= 50)
            return;
        games.push_back(game);
        gameTimes.push_back(0);
    }
    if (games[i].address != game.address && SDL_GetTicks() - gameTimes[i] <= SEARCH_MS / 2)
        return;                 /* the first answer came the shorter way */
    games[i] = game;
    gameTimes[i] = SDL_GetTicks();
}

/* ---- all of it ---- */

static void packetRead(const UdpAddress &from, const uint8_t *data, int size)
{
    Reader packet(data, size);
    bool magic = packet.U32() == MAGIC;
    int version = packet.U8(), type = packet.U8(), i;

    if (!magic || !packet.ok)
        return;
    if (version != VERSION) {           /* these three stay as they are in all versions */
        if (hosting && type == PACKET_PLAYER)
            noSend(from, packet.U32(), NO_VERSION);
        else if (hosting && type == PACKET_SEARCH)
            gameSend(from, packet.U32());
        else if (type == PACKET_GAME)
            gameRead(from, packet, true);
        else if (type == PACKET_NO)
            noRead(from, packet);
        return;
    }
    if (hosting && type == PACKET_SEARCH) {
        uint32_t id = packet.U32();

        if (packet.ok)
            gameSend(from, id);
    } else if (hosting && type == PACKET_PLAYER)
        playerRead(from, packet);
    else if (!hosting && type == PACKET_HOST)
        hostRead(from, packet);
    else if (!hosting && type == PACKET_GAME)
        gameRead(from, packet, false);
    else if (!hosting && type == PACKET_NO)
        noRead(from, packet);
    else if (type == PACKET_BYE) {
        uint32_t id = packet.U32();

        if (hosting) {
            for (i = 1; i < PLAYERS; i++)
                if (peers[i].used && peers[i].id == id && packet.ok)
                    peers[i].used = false;
            lobbyFill();
        } else if ((state == NET_JOIN || state == NET_LOBBY) && id == myId && udpSame(from, hostAddress))
            lost("The host has closed the game.");
    }
}

void netPoll(void)
{
    uint8_t data[PACKET_MAX + 100];
    UdpAddress from;
    uint64_t now;
    int size, i, most = 200;
    bool first = true;

    if (state == NET_OFF)
        return;
    while (most-- > 0 && state != NET_OFF && (size = udpReceive(&from, data, sizeof(data))) >= 0)
        packetRead(from, data, size);
    now = SDL_GetTicks();
    if (state == NET_SEARCH) {
        for (i = (int)games.size() - 1; i >= 0; i--) {
            if (now - gameTimes[i] > GAME_MS) {
                games.erase(games.begin() + i);
                gameTimes.erase(gameTimes.begin() + i);
            }
        }
        if (!sent || now - sent >= SEARCH_MS) {
            Writer packet(PACKET_SEARCH);

            packet.U32(searchId);
            udpBroadcast(options.port, packet.bytes.data(), packet.bytes.size());
            sent = now;
        }
        return;
    }
    if (hosting) {
        peersCheck();
        raceCheck();
        if (options.host > 1 && !netMissing() && peerCount() >= options.host && mainFunc == menuRun) {
            options.host = 1;   /* only the first race begins by itself */
            netStart();
        }
    } else if (state == NET_JOIN && now - joinBegan > JOIN_MS)
        lost("No answer from this address.");
    else if (state == NET_LOBBY && now - hostHeard > (inRace && race.steps.empty() ? LOADING_MS : SILENT_MS))
        lost("The connection to the host was lost.");
    if (state != NET_JOIN && state != NET_LOBBY)
        return;
    if (!sendNow && sent && now - sent < (uint64_t)(lobby.running ? STEP_MS : LOBBY_MS))
        return;
    sendNow = false;
    sent = now;
    if (!hosting) {
        playerSend();
        return;
    }
    for (i = 1; i < PLAYERS; i++) {
        if (peers[i].used) {
            if (first)
                lobbyFill();
            first = false;
            hostSend(i);
        }
    }
}

/* ---- the race, on all computers ---- */

bool netStarting(void)
{
    return starting;
}

bool netRace(void)
{
    return racing;
}

int netView(void)
{
    return view;
}

bool netGone(int car)
{
    return racing && car <= settings.twoPlayers && gone & 1 << playerPads[car];
}

bool netAnyGone(void)
{
    return racing && someoneGone;
}

int netOpponents(void)
{
    return race.opponents;
}

void netPlayerOut(int car)
{
    if (!racing)
        return;
    if (car == view)
        view = 0;               /* from now on we watch */
    else if (view > car)
        view--;
}

void netRaceInit(void)
{
    int i;

    if (!starting)
        return;
    starting = false;
    racing = true;
    view = me;
    savedSettings = settings;
    savedFixes = fixBugs;
    savedOneLap = cheats.oneLap;
    tablesGet(&savedTables);
    settings.world = race.world;
    settings.gameLevel = race.level;
    settings.gameMode = race.mode;
    settings.twoPlayers = race.count - 1;
    settings.raceWon = 0;
    for (i = 0; i < PLAYERS; i++)
        settings.controls[i].kind = i < race.count ? race.kinds[i] : 0;
    fixBugs = race.fixes;
    cheats.oneLap = race.oneLap != 0;
    tablesSet(&race.tables);
    portRandState = race.seed;
}

/* The next race of the championship, on the host. */
static void cupStep(bool won)
{
    if (won && lobby.world < 2)
        lobby.world++;
    else if (won) {
        netMessage = "You won the championship!";
        cupReset();
    } else if (--lobby.tries == 0) {
        netMessage = "You lost the championship. It starts again.";
        cupReset();
    }
}

void netRaceExit(void)
{
    bool finished = raceStage >= 3 && !raceQuit, won = settings.raceWon != 0;
    int i;

    if (!racing)
        return;
    racing = false;
    inRace = false;
    aborted = false;
    settings.world = savedSettings.world;
    settings.gameLevel = savedSettings.gameLevel;
    settings.gameMode = savedSettings.gameMode;
    settings.twoPlayers = savedSettings.twoPlayers;
    settings.raceTwoPlayers = savedSettings.raceTwoPlayers;
    settings.raceWon = savedSettings.raceWon;
    for (i = 0; i < PLAYERS; i++)
        settings.controls[i].kind = savedSettings.controls[i].kind;
    fixBugs = savedFixes;
    cheats.oneLap = savedOneLap;
    tablesSet(&savedTables);
    if (finished && race.mode == 0) {
        if (won && race.world == 2 && settings.levelsOpen == race.level && race.level < 2)      /* as after a championship on one computer */
            settings.levelsOpen++;
        if (hosting)
            cupStep(won);
        else if (won && race.world == 2)
            netMessage = "You won the championship!";
    }
    raceQuit = 1;               /* back to the menu */
    sendNow = true;
}

/* The race is over for us, or we have left it. From here on it runs by itself. */
static bool over(void)
{
    if (raceStage < 3 && raceFade < 0 && inRace)
        return false;
    if (inRace) {
        inRace = false;
        sendNow = true;
    }
    return true;
}

static void quit(void)
{
    raceQuit = 1;
    if (raceFade < 0)
        raceFade = 0;
}

static void padsSay(NetPad pad)
{
    std::vector<NetPad> &pads = race.pads[me];

    while (pads.size() < stepNumber + (uint32_t)delay)
        pads.push_back(pad);
    stepsMake();
    sendNow = true;
}

/* The host measures for whom it has to wait, and lets them say earlier what they do. */
static void stallMeasure(uint64_t time)
{
    int i;

    for (i = 1; i < race.count; i++) {
        Peer &p = peers[race.slots[i]];

        if (race.left[i] || race.pads[i].size() > stepNumber)
            continue;
        p.stall += (float)time;
        if (p.stall >= STALL_MS && p.delay < DELAY_MAX) {
            p.delay++;
            p.stall = 0;
        }
    }
}

static void marginMeasure(void)
{
    static uint32_t least[PLAYERS];
    int i;

    for (i = 1; i < race.count; i++) {
        Peer &p = peers[race.slots[i]];
        uint32_t margin = (uint32_t)race.pads[i].size() - SDL_min((uint32_t)race.pads[i].size(), stepNumber);

        least[i] = stepNumber % DELAY_STEPS == 1 ? margin : SDL_min(least[i], margin);
        if (stepNumber % DELAY_STEPS == 0 && stepNumber) {
            if (least[i] >= 3 && p.delay > DELAY_MIN)
                p.delay--;
            p.stall = 0;
        }
    }
}

bool netHold(void)
{
    uint64_t now;

    if (!racing)
        return false;
    netPoll();
    if (aborted) {
        aborted = false;
        inRace = false;
        if (raceStage < 3)
            quit();
    }
    if (over())
        return false;
    if (race.pads[me].empty())          /* everything is loaded */
        padsSay(NetPad());
    if (stepNumber < race.steps.size()) {
        waitBegan = 0;
        return false;
    }
    if (keys[DIK_ESCAPE]) {
        quit();
        over();
        return false;
    }
    now = SDL_GetTicks();
    if (!waitBegan)
        waitBegan = waitBefore = now;
    if (hosting && stepNumber)
        stallMeasure(now - waitBefore);
    waitBefore = now;
    if (now - waitBegan > 500 && now - waitDrawn > 50) {
        waitDrawn = now;
        dd.Present();
    }
    SDL_Delay(1);
    return true;
}

void netStep(void)
{
    NetPad mine;
    int i;

    if (!racing)
        return;
    if (over()) {
        for (i = 0; i < PLAYERS; i++) {
            pads[i].x = 0;
            pads[i].buttons = 0;
        }
        return;
    }
    const Step step = race.steps[stepNumber];

    mine.x = pads[0].x;
    mine.buttons = (uint16_t)pads[0].buttons;
    unk468f8c = unk468f90 = STEP_TIME;
    for (i = 0; i < PLAYERS; i++) {
        pads[i].x = step.pads[i].x;
        pads[i].buttons = step.pads[i].buttons;
    }
    gone = step.gone;
    someoneGone = someoneGone || gone;
    if (stepNumber && stepNumber % HASH_STEPS == 0) {
        hashStep = stepNumber;
        hashValue = stateHash(NULL) ^ portRandState;
        if (hosting)
            hashCheck(hashStep, hashValue);
    }
    if (hosting)
        marginMeasure();
    stepNumber++;
    padsSay(mine);
}

int netWait(void)
{
    size_t ahead = race.steps.size() > stepNumber ? race.steps.size() - stepNumber : 0;

    if (options.scripted || !inRace)
        return STEP_TIME;
    return ahead > 20 ? STEP_TIME / 4 : ahead > 3 ? STEP_TIME * 9 / 10 : STEP_TIME;     /* catch up with the others */
}

void netDraw(SDL_Renderer *renderer)
{
    float letter = 1.5f * (float)dd.height / 480.0f, width;
    std::string line;
    int i;

    if (!racing || !waitBegan || mainFunc != gameUpdate || SDL_GetTicks() - waitBegan < 500 || !inRace)
        return;
    line = "Waiting for ";
    if (hosting) {
        std::string names;

        for (i = 1; i < race.count; i++)
            if (!race.left[i] && race.pads[i].size() <= stepNumber)
                names += (names.empty() ? "" : ", ") + lobby.players[race.slots[i]].name;
        line += names.empty() ? "the others" : names;
    } else
        line += "the others";
    line += " ... Esc: leave";
    width = (float)SDL_utf8strlen(line.c_str()) * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;
    SDL_SetRenderScale(renderer, letter, letter);
    for (i = 1; i >= 0; i--) {
        int c = i ? 0 : 255;

        SDL_SetRenderDrawColor(renderer, (Uint8)c, (Uint8)c, (Uint8)c, 255);
        SDL_RenderDebugText(renderer, ((float)dd.width / letter - width) / 2 + (float)i, (float)dd.height / letter / 2 + (float)i, line.c_str());
    }
    SDL_SetRenderScale(renderer, 1, 1);
}
