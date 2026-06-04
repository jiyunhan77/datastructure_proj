#include "Game.h"
#include "MapImage.h"
#include "TerminalStyle.h"
#include "ds/Sorting.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <ctime>

// Leaderboard file: past players' scores accumulate here across runs.
static const char* SCORES_FILE = "scores.txt";

// -----------------------------------------------------------------------------
// Small helpers
// -----------------------------------------------------------------------------

static std::string trim(const std::string& s) {
    int start = 0;
    int end = (int)s.size();
    while (start < end && std::isspace((unsigned char)s[start])) ++start;
    while (end > start && std::isspace((unsigned char)s[end - 1])) --end;
    return s.substr(start, end - start);
}

// A multiple-choice question: a prompt, exactly three options, one correct index.
struct ChoiceQuestion {
    const char* prompt;
    const char* options[3];
    char answer;  // '1', '2', or '3'
};

// Pick a random index in [0, n). Used to vary which question a monster asks.
static int pickIndex(int n) {
    return std::rand() % n;
}

static void printRule(const std::string& title) {
    std::cout << term::Bold << term::Cyan
              << "\n╔══ " << title << " ══╗"
              << term::Reset << "\n";
}

// Ask one random question drawn from the pool; return true if answered correctly.
static bool askChoice(const ChoiceQuestion* pool, int n) {
    const ChoiceQuestion& q = pool[pickIndex(n)];
    std::cout << term::Bold << q.prompt << term::Reset << "\n";
    for (int i = 0; i < 3; ++i) {
        std::cout << "  " << term::color(term::Cyan, std::to_string(i + 1) + ")")
                  << " " << q.options[i] << "\n";
    }
    std::cout << term::command("정답 (1-3): ");
    std::string line;
    std::getline(std::cin, line);
    line = trim(line);
    return line.size() == 1 && line[0] == q.answer;
}

// An English-vocabulary question: a word and three candidate meanings.
struct VocabQuestion {
    const char* word;
    const char* options[3];
    char answer;  // '1', '2', or '3'
};

// The word pool George asks at C404. The Vocabulary List item previews these.
static const VocabQuestion VOCAB_POOL[] = {
    {"abandon",  {"to build carefully", "to give up completely", "to celebrate"}, '2'},
    {"ancient",  {"very old", "brand new", "very large"}, '1'},
    {"fragile",  {"very heavy", "brightly colored", "easily broken"}, '3'},
    {"generous", {"often angry", "willing to give freely", "very quiet"}, '2'},
    {"rapid",    {"very fast", "very slow", "very tall"}, '1'},
    {"brave",    {"telling lies", "feeling tired", "showing courage"}, '3'},
};
static const int VOCAB_COUNT = (int)(sizeof(VOCAB_POOL) / sizeof(VOCAB_POOL[0]));

// Ask one random vocabulary question; return true if answered correctly.
static bool askVocab() {
    const VocabQuestion& q = VOCAB_POOL[pickIndex(VOCAB_COUNT)];
    std::cout << "영단어 " << term::item(q.word)
              << "의 뜻은 무엇일까요?\n";
    for (int i = 0; i < 3; ++i) {
        std::cout << "  " << term::color(term::Cyan, std::to_string(i + 1) + ")")
                  << " " << q.options[i] << "\n";
    }
    std::cout << term::command("정답 (1-3): ");
    std::string line;
    std::getline(std::cin, line);
    line = trim(line);
    return line.size() == 1 && line[0] == q.answer;
}

// Wandering wraiths quiz the player on quick typing. Undergraduate wraiths
// throw a single word; graduate wraiths throw a short sentence.
static const char* WRAITH_WORDS[] = {
    "energy", "binary", "kentech", "dungeon",
    "library", "graduate", "algorithm", "professor",
};
static const int WRAITH_WORD_COUNT =
    (int)(sizeof(WRAITH_WORDS) / sizeof(WRAITH_WORDS[0]));

static const char* WRAITH_SENTENCES[] = {
    "Kang Minwoo never leaves the lab",
    "Professor please check my email",
    "The experiment failed but I am fine",
    "Tomorrow's meeting is scarier than a paper",
    "Save the data before the coffee gets cold",
};
static const int WRAITH_SENTENCE_COUNT =
    (int)(sizeof(WRAITH_SENTENCES) / sizeof(WRAITH_SENTENCES[0]));

// Chance (percent) that a wraith ambushes the player after each command.
static const int AMBUSH_PERCENT = 18;
// Seconds allowed to retype the wraith's word/sentence before it strikes.
static const int TYPE_LIMIT_SEC = 10;

// One Heart is worth this many score: it sets shop prices and the clear bonus
// (leftover Hearts are converted to score when the game is completed).
static const int HEART_SCORE = 7;

// Cafe STAY sells these for score; each restores Hearts when `use`d.
struct ShopGood {
    const char* name;
    const char* desc;
    int price;  // cost in score
    int heal;   // Hearts restored on use
};
static const ShopGood SHOP_GOODS[] = {
    {"Coffee",    "따뜻한 커피. 하트를 1칸 회복합니다.", 15, 1},
    {"Financier", "버터 향이 진한 휘낭시에. 하트를 2칸 회복합니다.",   30, 2},
};
static const int SHOP_GOOD_COUNT =
    (int)(sizeof(SHOP_GOODS) / sizeof(SHOP_GOODS[0]));

// Look up a shop good by name, or nullptr if it is not sold here.
static const ShopGood* findShopGood(const std::string& name) {
    for (int i = 0; i < SHOP_GOOD_COUNT; ++i) {
        if (name == SHOP_GOODS[i].name) return &SHOP_GOODS[i];
    }
    return nullptr;
}

// -----------------------------------------------------------------------------
// Construction & world setup
// -----------------------------------------------------------------------------

Game::Game()
    : dungeon(), player("Explorer"),
      moveHistory(), eventQueue(), scoreTree(),
      running(true), gameCleared(false) {
    std::srand((unsigned)std::time(nullptr));  // vary which quiz question appears
    buildKentechWorld();
    seedEvents();
    loadScores();
}

void Game::buildKentechWorld() {
    // Create the 7 rooms.
    int hall    = dungeon.addRoom("KENTECH Hall",
        "켄텍의 중앙 홀. 사방으로 뻗은 복도 끝에서 이상할 만큼 조용한 기척이 느껴진다.");
    int a205    = dungeon.addRoom("A205",
        "칠판 가득 스택, 큐, 트리 그림이 빼곡하다. 분필 먼지마저 재귀적으로 흩날리는 강의실.");
    int iot     = dungeon.addRoom("IoT Laboratory",
        "엉킨 전선과 깜빡이는 LED, 납땜 냄새가 뒤섞인 연구실. 어딘가에서 이진수가 속삭인다.");
    int c404    = dungeon.addRoom("C404",
        "영어 세미나실. 책상마다 사전이 탑처럼 쌓여 있고, 단어 하나하나가 함정처럼 보인다.");
    int library = dungeon.addRoom("Library",
        "숨소리도 조심스러워지는 도서관. 살아남는 데 필요한 단서들이 책장 사이에 숨어 있다.");
    int cafe    = dungeon.addRoom("Cafe STAY",
        "따뜻한 조명과 커피 향이 감도는 카페. 잠깐이라도 여기서는 던전이 아닌 것 같다.");
    int station = dungeon.addRoom("Bus Station",
        "켄텍 버스 정류장. 집으로 가는 길목에서 마지막 시험관이 조용히 기다리고 있다.");

    // Wire up the graph (undirected edges).
    dungeon.connectRooms(hall, a205);
    dungeon.connectRooms(hall, iot);
    dungeon.connectRooms(hall, c404);
    dungeon.connectRooms(hall, library);
    dungeon.connectRooms(hall, cafe);
    dungeon.connectRooms(iot, library);
    dungeon.connectRooms(cafe, station);

    // Items. (Cafe STAY's Coffee/Financier are sold at its shop, not free here.)
    Room* libRoom  = dungeon.getRoom(library);
    if (libRoom != nullptr) {
        libRoom->addItem(Item("VocabularyList",
            "George의 단어 공격을 대비해 적어둔 비밀 단어장.", 15));
        libRoom->addItem(Item("Map",
            "누군가 급하게 손으로 그린 켄텍 던전 지도.", 10));
        libRoom->addItem(Item("Timetable",
            "교수님들의 동선이 적힌 시간표. 도전 순서를 알려준다.", 5));
    }

    // Monsters / professors guarding the rooms.
    Room* a205Room    = dungeon.getRoom(a205);
    Room* iotRoom     = dungeon.getRoom(iot);
    Room* c404Room    = dungeon.getRoom(c404);
    Room* stationRoom = dungeon.getRoom(station);
    if (a205Room != nullptr) {
        a205Room->addMonster(Monster("SeungHyeon Yoon",
            30, MissionType::DataStructureQuiz));
    }
    if (iotRoom != nullptr) {
        iotRoom->addMonster(Monster("Hyunwoo Lee",
            30, MissionType::BinaryGame));
    }
    if (c404Room != nullptr) {
        c404Room->addMonster(Monster("George",
            30, MissionType::EnglishDefinition));
    }
    if (stationRoom != nullptr) {
        stationRoom->addMonster(Monster("EunJeong Kim",
            100, MissionType::FinalQuiz));
    }

    // Player starts at KENTECH Hall.
    player.setCurrentRoomId(hall);
    Room* startRoom = dungeon.getRoom(hall);
    if (startRoom != nullptr) startRoom->setVisited(true);
}

void Game::seedEvents() {
    eventQueue.enqueue(GameEvent(
        "켄텍 복도를 차가운 바람이 훑고 지나간다. 누군가 방금 지나간 것 같다.", 0));
    eventQueue.enqueue(GameEvent(
        "벽에 붙은 쪽지를 발견했다. '모든 방에는 이유가 있다.' 용기가 조금 생긴다.", 5));
    eventQueue.enqueue(GameEvent(
        "갑자기 알 수 없는 의욕이 차오른다. 오늘은 자료구조도 이길 수 있을 것 같다.", 10));
    eventQueue.enqueue(GameEvent(
        "헐거운 바닥 타일에 발이 걸렸다. 체면은 조금 잃었지만 하트는 무사하다.", 0));
}

// Load past players from the leaderboard file into the BST. Each line is
// "<score> <name>"; the name may contain spaces. Missing file = empty board.
void Game::loadScores() {
    std::ifstream in(SCORES_FILE);
    if (!in) return;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream iss(line);
        int score;
        if (!(iss >> score)) continue;
        std::string name;
        std::getline(iss, name);
        name = trim(name);
        if (!name.empty()) scoreTree.insert(ScoreRecord(name, score));
    }
}

// Remove the leaderboard file so the next run starts with an empty ranking.
void Game::resetScores() {
    if (std::remove(SCORES_FILE) == 0) {
        std::cout << "명예의 전당을 초기화했습니다 (" << SCORES_FILE << " 삭제).\n";
    } else {
        std::cout << "초기화할 기록이 없습니다 (" << SCORES_FILE << " 없음).\n";
    }
}

// Rewrite the whole leaderboard from the BST so the latest play persists.
void Game::saveScores() {
    int n = scoreTree.size();
    ScoreRecord* records = new ScoreRecord[n > 0 ? n : 1];
    int count = scoreTree.copyInto(records, n);

    std::ofstream out(SCORES_FILE);
    if (out) {
        for (int i = 0; i < count; ++i) {
            out << records[i].score << ' ' << records[i].playerName << "\n";
        }
    }
    delete[] records;
}

// -----------------------------------------------------------------------------
// UI
// -----------------------------------------------------------------------------

void Game::printBanner() const {
    std::cout << term::Bold << term::Green
              << "╔════════════════════════════════════╗\n"
              << "║        KENTECH 던전 탈출기         ║\n"
              << "╚════════════════════════════════════╝"
              << term::Reset << "\n";
}

void Game::printHelp() const {
    printRule("명령어");
    std::cout << "  " << term::command("help") << "                  명령어 목록을 펼친다\n"
              << "  " << term::command("look") << "                  현재 장소를 다시 살펴본다\n"
              << "  " << term::command("move [room name]") << "      연결된 장소로 이동한다\n"
              << "  " << term::command("return") << "                KENTECH Hall로 바로 돌아간다\n"
              << "  " << term::command("take <item name>") << "      눈앞의 아이템을 챙긴다\n"
              << "  " << term::command("inventory") << "             가방 속 아이템을 확인한다\n"
              << "  " << term::command("undo") << "                  직전 장소로 한 걸음 되돌아간다\n"
              << "  " << term::command("event") << "                 이벤트나 교수님의 미션을 진행한다\n"
              << "  " << term::command("scores") << "                점수 랭킹을 확인한다\n"
              << "  " << term::command("sortscores") << "            정렬 알고리즘으로 점수를 보여준다\n"
              << "  " << term::command("sortitems") << "             현재 방 아이템을 가치순으로 정렬한다\n"
              << "  " << term::command("vocab") << "                 VocabularyList를 펼쳐 본다\n"
              << "  " << term::command("timetable") << "             교수님 도전 순서를 확인한다\n"
              << "  " << term::command("combine") << "               KeyPiece 3개를 Key로 합친다\n"
              << "  " << term::command("shop") << "                  Cafe STAY 메뉴를 본다\n"
              << "  " << term::command("buy [item name]") << "       이름으로 사거나 번호로 고른다\n"
              << "  " << term::command("use <item name>") << "       회복 아이템을 사용한다\n"
              << "  " << term::command("map") << "                   던전 그래프와 지도를 확인한다\n"
              << "  " << term::command("status") << "                현재 상태를 확인한다\n"
              << "  " << term::command("quit") << "                  모험을 끝낸다\n";
}

void Game::look() const {
    const Room* room = dungeon.getRoom(player.getCurrentRoomId());
    if (room == nullptr) {
        std::cout << "지금 있는 장소가 이상합니다. 던전의 좌표가 꼬였어요.\n";
        return;
    }

    room->printDescription();

    std::cout << "\n" << term::Bold << term::Blue
              << "이어진 장소" << term::Reset << ":\n";
    dungeon.printConnectionsOf(room->getId());

    std::cout << "\n" << term::Dim
              << term::command("help") << term::Dim
              << "로 명령어를 확인하거나, " << term::command("event")
              << term::Dim << "로 이 장소의 사건을 건드려보세요." << term::Reset << "\n";
}

// -----------------------------------------------------------------------------
// Commands
// -----------------------------------------------------------------------------

// Typing `move <room name>` jumps straight to a connected room by name.
void Game::moveByRoomName(const std::string& roomName) {
    if (roomName.empty()) {
        // Bare `move`: show the choices and let the player pick by number.
        moveInteractive();
        return;
    }

    int current = player.getCurrentRoomId();
    int next = dungeon.findNeighborByName(current, roomName);
    if (next == -1) {
        std::cout << term::warning("지금은 ")
                  << term::room(roomName)
                  << term::warning("에 바로 갈 수 없습니다.")
                  << " 연결을 보려면 " << term::command("map") << "을 입력하세요.\n";
        return;
    }

    moveToRoom(next);
}

// Bare `move`: list the rooms reachable from here and move to the chosen number.
void Game::moveInteractive() {
    int current = player.getCurrentRoomId();
    int n = dungeon.neighborCount(current);
    if (n == 0) {
        std::cout << term::warning("여기서는 더 이동할 곳이 없습니다.") << "\n";
        return;
    }

    std::cout << term::Bold << "어디로 이동할까요?" << term::Reset << "\n";
    for (int i = 0; i < n; ++i) {
        const Room* r = dungeon.getRoom(dungeon.getNeighbor(current, i));
        if (r != nullptr) {
            std::string label = r->getName();
            if (r->getName() == "Bus Station"
                && player.getInventory().findItem("Key") == nullptr) {
                label += " (잠김 - Key 필요)";
            }
            std::cout << "  " << term::color(term::Cyan, std::to_string(i + 1) + ")")
                      << " " << label << "\n";
        }
    }
    std::cout << term::command("번호를 고르세요 (Enter만 누르면 취소): ");

    std::string line;
    std::getline(std::cin, line);
    line = trim(line);
    if (line.empty()) {
        std::cout << term::Dim << "이동을 취소했습니다." << term::Reset << "\n";
        return;
    }

    int choice = 0;
    std::istringstream iss(line);
    if (!(iss >> choice) || choice < 1 || choice > n) {
        std::cout << term::warning("잘못된 선택입니다.") << "\n";
        return;
    }

    moveToRoom(dungeon.getNeighbor(current, choice - 1));
}

// Shared movement: record history for undo, arrive, score, and describe.
void Game::moveToRoom(int destinationId) {
    // The Bus Station gate stays locked until the player forges the Key.
    const Room* dest = dungeon.getRoom(destinationId);
    if (dest != nullptr && dest->getName() == "Bus Station"
        && player.getInventory().findItem("Key") == nullptr) {
        std::cout << term::warning("Bus Station으로 가는 길은 잠겨 있습니다.")
                  << " 문을 열려면 " << term::item("Key") << "가 필요합니다.\n";
        return;
    }

    moveHistory.push(player.getCurrentRoomId());
    player.setCurrentRoomId(destinationId);

    Room* arrived = dungeon.getRoom(destinationId);
    if (arrived != nullptr) arrived->setVisited(true);

    // Room-specific arrival behavior.
    if (arrived != nullptr && arrived->getName() == "Library") {
        libraryHint();
    }

    look();

    if (arrived != nullptr && arrived->getName() == "Cafe STAY") {
        showShop();
    }
}

// Jump straight back to KENTECH Hall (the central hub) from anywhere.
void Game::returnToHall() {
    int hallId = dungeon.findRoomIdByName("KENTECH Hall");
    if (hallId == -1) {
        std::cout << term::warning("지도에서 KENTECH Hall을 찾을 수 없습니다.") << "\n";
        return;
    }
    if (player.getCurrentRoomId() == hallId) {
        std::cout << "이미 " << term::room("KENTECH Hall") << "에 있습니다.\n";
        return;
    }
    moveToRoom(hallId);
}

void Game::undoMove() {
    int previousRoom = -1;
    if (!moveHistory.pop(previousRoom)) {
        std::cout << term::Dim << "되돌아갈 발자국이 없습니다." << term::Reset << "\n";
        return;
    }
    player.setCurrentRoomId(previousRoom);
    std::cout << term::color(term::Blue, "조심스럽게 이전 장소로 되돌아갑니다.") << "\n";
    look();
}

void Game::takeItem(const std::string& itemName) {
    if (itemName.empty()) {
        std::cout << "무엇을 챙길까요? 예: " << term::command("take Map") << "\n";
        return;
    }

    Room* room = dungeon.getRoom(player.getCurrentRoomId());
    if (room == nullptr) {
        std::cout << term::warning("현재 장소 정보가 이상합니다.") << "\n";
        return;
    }

    Item item;
    if (!room->takeItem(itemName, item)) {
        std::cout << "여기에는 " << term::item(itemName) << "라는 아이템이 없습니다.\n";
        return;
    }

    player.getInventory().addItem(item);
    player.addScore(item.getValue());
    std::cout << term::color(term::Green, "아이템을 챙겼습니다: ")
              << term::item(item.getName()) << " "
              << term::color(term::Yellow, "(+" + std::to_string(item.getValue()) + "점)")
              << "\n";
}

void Game::processOneEvent() {
    GameEvent event;
    if (!eventQueue.dequeue(event)) {
        std::cout << term::Dim << "지금은 더 이상 일어날 사건이 없습니다." << term::Reset << "\n";
        return;
    }
    std::cout << term::Bold << term::Blue << "이벤트" << term::Reset
              << ": " << event.description << "\n";
    player.printStatus();
}

void Game::showScores() {
    printRule("명예의 전당");
    std::cout << term::Dim << "BST 순회 결과: 높은 점수부터 표시" << term::Reset << "\n";
    scoreTree.printDescending();
}

// Pull every record out of the BST, append the live (in-progress) score, then
// run our manual selection sort. Demonstrates the Sorting algorithm separately
// from the BST's own ordering.
void Game::showSortedScores() {
    int n = scoreTree.size();
    ScoreRecord* records = new ScoreRecord[n + 1];

    int count = scoreTree.copyInto(records, n);
    records[count++] = ScoreRecord(player.getName(), player.getScore());

    sortScoresDescending(records, count);

    printRule("정렬된 점수표");
    std::cout << term::Dim << "선택 정렬로 직접 정렬한 결과" << term::Reset << "\n";
    for (int i = 0; i < count; ++i) {
        std::cout << "  " << term::Bold << (i + 1) << "." << term::Reset << " "
                  << records[i].playerName << " - "
                  << term::color(term::Yellow, std::to_string(records[i].score))
                  << "\n";
    }

    delete[] records;
}

void Game::showSortedRoomItems() const {
    const Room* room = dungeon.getRoom(player.getCurrentRoomId());
    if (room == nullptr) {
        std::cout << term::warning("현재 장소 정보가 이상합니다.") << "\n";
        return;
    }

    int count = room->itemCount();
    if (count == 0) {
        std::cout << term::Dim << "이 방에는 정렬할 아이템이 없습니다." << term::Reset << "\n";
        return;
    }

    Item* copy = new Item[count];
    for (int i = 0; i < count; ++i) copy[i] = room->getItem(i);

    sortItemsByValueDescending(copy, count);

    printRule("가치순 아이템 목록");
    for (int i = 0; i < count; ++i) {
        std::cout << "  - ";
        copy[i].print();
    }

    delete[] copy;
}

// The map is only available once the player has picked up the Map item in the
// Library. We print the graph adjacency (the data structure) and also pop up a
// drawn image of the dungeon.
void Game::showMap() {
    if (player.getInventory().findItem("Map") == nullptr) {
        std::cout << "아직 " << term::item("Map")
                  << "이 없습니다. " << term::room("Library")
                  << "에서 찾아 " << term::command("take Map") << "으로 챙기세요.\n";
        return;
    }
    dungeon.printMap();
    // Render the drawn map inline. The Sixel bytes are compiled into the program
    // (see MapImage.h), so nothing is read from disk at run time. Terminals
    // without Sixel support will show this as stray characters.
    std::cout << term::Dim
              << "(아래 지도 이미지는 Sixel을 지원하는 터미널에서만 제대로 보입니다.)"
              << term::Reset << "\n";
    std::cout << MAP_SIXEL << std::endl;
}

// -----------------------------------------------------------------------------
// Encounters / missions
// -----------------------------------------------------------------------------

void Game::runEncounter() {
    Room* room = dungeon.getRoom(player.getCurrentRoomId());
    if (room == nullptr) return;
    Monster* monster = room->getActiveMonster();
    if (monster == nullptr) {
        std::cout << term::Dim << "지금 이곳에는 도전할 상대가 없습니다."
                  << term::Reset << "\n";
        return;
    }

    // Enforce the defeat order: you need the item the previous monster dropped.
    std::string need = missionPrereqItem(monster->getMission());
    if (!need.empty() && player.getInventory().findItem(need) == nullptr) {
        std::cout << term::color(term::Magenta, monster->getName())
                  << " 교수님은 아직 당신을 상대해주지 않습니다.\n"
                  << "먼저 " << term::item(need) << "가 필요합니다. 순서는 "
                  << term::command("timetable") << "로 확인하세요.\n";
        return;
    }

    std::cout << term::Bold << term::Magenta
              << "\n⚔  " << monster->getName() << " 교수님이 당신을 시험합니다! ⚔"
              << term::Reset << "\n";
    bool win = false;
    switch (monster->getMission()) {
        case MissionType::DataStructureQuiz: win = runDataStructureQuiz(); break;
        case MissionType::BinaryGame:        win = runBinaryGame(); break;
        case MissionType::EnglishDefinition: win = runEnglishDefinition(); break;
        case MissionType::FinalQuiz:         win = runKentechQuiz(); break;
        default:
            std::cout << term::Dim << "(이 상대에게는 연결된 미션이 없습니다.)" << term::Reset << "\n";
            return;
    }

    if (win) {
        monster->markDefeated();
        int reward = monster->getRewardScore();
        player.addScore(reward);
        if (monster->getMission() != MissionType::FinalQuiz) {
            std::cout << term::color(term::Green, "미션 클리어!")
                      << " " << term::color(term::Yellow, "+" + std::to_string(reward) + "점")
                      << "\n";
        }
        dropMissionRewards(monster->getMission());
        if (monster->getMission() == MissionType::FinalQuiz) {
            gameCleared = true;
            std::cout << term::color(term::Yellow, "+" + std::to_string(reward) + "점") << "\n";
            std::cout << term::Bold << term::Green
                      << "\n*** 마지막 미션을 클리어했습니다. 탈출의 길이 열립니다. ***"
                      << term::Reset << "\n";
            // Convert any Hearts left standing into score.
            int hpBonus = player.getHp() * HEART_SCORE;
            player.addScore(hpBonus);
            std::cout << "남은 하트 보너스: " << term::color(term::Red, std::to_string(player.getHp()))
                      << " x " << HEART_SCORE
                      << " = " << term::color(term::Yellow, "+" + std::to_string(hpBonus) + "점")
                      << "\n";
        }
    } else {
        player.loseHeart();
        if (monster->getMission() != MissionType::FinalQuiz) {
            std::cout << term::warning("미션 실패. 하트가 1칸 깎였습니다.") << "\n";
        } else {
            std::cout << term::warning("하트 -1") << "\n";
        }
        if (!player.isAlive()) {
            std::cout << term::warning("하트가 모두 사라졌습니다...") << "\n";
        }
    }
    player.printStatus();
}

bool Game::runDataStructureQuiz() {
    static const ChoiceQuestion pool[] = {
        {"나중에 들어온 것이 먼저 나가는 LIFO 방식의 자료구조는?",
         {"Queue", "Stack", "Binary Search Tree"}, '2'},
        {"먼저 들어온 것이 먼저 나가는 FIFO 방식의 자료구조는?",
         {"Stack", "Queue", "Graph"}, '2'},
        {"이진 탐색 트리를 중위 순회하면 값은 어떤 순서로 방문될까요?",
         {"오름차순 정렬", "무작위 순서", "삽입의 역순"}, '1'},
        {"단일 연결 리스트의 맨 앞에 새 노드를 넣는 시간 복잡도는?",
         {"O(n)", "O(log n)", "O(1)"}, '3'},
        {"여러 방이 서로 연결된 던전을 표현하기 가장 좋은 구조는?",
         {"Graph", "Stack", "Queue"}, '1'},
    };
    return askChoice(pool, (int)(sizeof(pool) / sizeof(pool[0])));
}

bool Game::runBinaryGame() {
    struct BinPair { int dec; const char* bin; };
    static const BinPair pool[] = {
        {10, "1010"}, {7, "111"}, {12, "1100"},
        {5, "101"}, {15, "1111"}, {9, "1001"},
    };
    const BinPair& p = pool[pickIndex((int)(sizeof(pool) / sizeof(pool[0])))];
    std::cout << term::Bold << "이진수 해킹" << term::Reset
              << ": 십진수 " << term::color(term::Yellow, std::to_string(p.dec))
              << "을 이진수로 입력하세요.\n"
              << term::command("정답: ");
    std::string line;
    std::getline(std::cin, line);
    return trim(line) == p.bin;
}

bool Game::runEnglishDefinition() {
    return askVocab();
}

bool Game::runKentechQuiz() {
    const int answer = pickIndex(50) + 1;
    std::cout << term::Bold << term::Magenta
              << "마지막 미션"
              << term::Reset << ": 1부터 50까지 숫자 중 하나를 맞혀야 버스에 탈 수 있습니다!\n"
              << term::color(term::Yellow, "기회는 총 5번입니다.") << "\n";

    for (int attempt = 1; attempt <= 5; ++attempt) {
        std::cout << term::command("추측 " + std::to_string(attempt) + "/5: ");
        std::string line;
        std::getline(std::cin, line);
        line = trim(line);

        int guess = 0;
        std::istringstream iss(line);
        if (!(iss >> guess) || guess < 1 || guess > 50) {
            std::cout << term::warning("1부터 50까지의 숫자를 입력해주세요.") << "\n";
            --attempt;
            continue;
        }

        if (guess == answer) {
            std::cout << term::color(term::Green,
                "좌석 02에 탑승했습니다! 문이 닫히고, 켄텍 던전이 멀어집니다.")
                << "\n";
            return true;
        }
        if (guess < answer) {
            std::cout << term::color(term::Blue, "낮습니다! 좀 더 높여보세요.") << "\n";
        } else {
            std::cout << term::color(term::Blue, "높습니다! 낮춰주세요.") << "\n";
        }
    }

    std::cout << term::warning("좌석 02가 떠나갔습니다. 다시 도전하세요.") << "\n";
    return false;
}

// Show the target text and read one line back, timing how long it took.
// Success requires an exact match typed within TYPE_LIMIT_SEC seconds.
// Note: the timer is checked when Enter is pressed (no mid-typing cutoff),
// which keeps this portable to any terminal.
bool Game::typeChallenge(const std::string& target) {
    std::cout << "제한 시간 "
              << term::color(term::Yellow, std::to_string(TYPE_LIMIT_SEC) + "초")
              << " 안에 아래 주문을 그대로 받아치세요:\n   " << term::Bold << target << term::Reset << "\n"
              << term::command("> ");
    time_t start = std::time(nullptr);
    std::string line;
    std::getline(std::cin, line);
    long elapsed = (long)(std::time(nullptr) - start);

    if (trim(line) != target) {
        std::cout << term::warning("오타가 났습니다! 망령이 '이래서 복붙이 중요하다'며 한 대 칩니다.") << "\n";
        return false;
    }
    if (elapsed > TYPE_LIMIT_SEC) {
        std::cout << term::warning("늦었습니다 (" + std::to_string(elapsed)
                  + "초)! 망령이 '그 속도로는 졸업 못 한다'며 하트를 긁고 갑니다.") << "\n";
        return false;
    }
    return true;
}

// A wandering wraith ambushes the player. Half the time it is an undergraduate
// (one word), half a graduate (a short sentence). Failure costs a Heart.
void Game::runWraithEncounter() {
    bool grad = pickIndex(2) == 0;
    std::string name = grad ? "대학원생 강민우의 망령"
                            : "켄텍 학부생의 망령";
    std::string target = grad
        ? WRAITH_SENTENCES[pickIndex(WRAITH_SENTENCE_COUNT)]
        : WRAITH_WORDS[pickIndex(WRAITH_WORD_COUNT)];

    std::cout << term::Bold << term::Red
              << "\n!!! " << name << "이 갑자기 나타났습니다! !!!"
              << term::Reset << "\n";
    if (grad) {
        std::cout << term::Dim
                  << "그는 다크서클을 휘날리며 말합니다. "
                  << "\"잠깐만요, 이거 디버깅하고 가실게요.\"\n"
                  << term::Reset;
    } else {
        std::cout << term::Dim
                  << "그는 과제 마감 3분 전의 눈빛으로 당신을 노려봅니다.\n"
                  << term::Reset;
    }

    if (typeChallenge(target)) {
        if (grad) {
            std::cout << term::color(term::Green, "정확히 입력했습니다. ")
                      << term::color(term::Magenta, "강민우")
                      << "가 \"오... 이건 인정\" 하고 커피 향 속으로 사라집니다!\n";
        } else {
            std::cout << term::color(term::Green, "정확히 입력했습니다. ")
                      << term::color(term::Magenta, name) << "이 과제 제출 버튼처럼 사라집니다!\n";
        }
    } else {
        player.loseHeart();
        std::cout << term::warning("하트 -1") << "\n";
        player.printStatus();
        if (!player.isAlive()) {
            std::cout << term::warning("하트가 모두 사라졌습니다...") << "\n";
        }
    }
}

// After each command there is a chance a wraith jumps out (idle or moving).
void Game::maybeRandomEncounter() {
    if (!running || gameCleared || !player.isAlive()) return;
    if (pickIndex(100) < AMBUSH_PERCENT) {
        runWraithEncounter();
    }
}

// The item a player must hold before this monster will accept a challenge.
// Empty string = no prerequisite (George is the first in the order).
std::string Game::missionPrereqItem(MissionType mission) const {
    switch (mission) {
        case MissionType::BinaryGame:        return "HyunwooPass";
        case MissionType::DataStructureQuiz: return "SeungHyeonPass";
        case MissionType::FinalQuiz:         return "Key";
        default:                             return "";
    }
}

// On defeat, each professor drops a key piece plus the pass for the next one.
void Game::dropMissionRewards(MissionType mission) {
    Inventory& inv = player.getInventory();
    switch (mission) {
        case MissionType::EnglishDefinition:  // George (1st)
            inv.addItem(Item("KeyPiece", "탈출 열쇠의 조각. 손에 쥐면 희미하게 따뜻하다.", 0));
            inv.addItem(Item("HyunwooPass",
                "IoT Laboratory의 Hyunwoo Lee 교수님에게 도전할 수 있는 증표.", 0));
            std::cout << "획득: " << term::item("KeyPiece")
                      << ", " << term::item("HyunwooPass") << ".\n";
            break;
        case MissionType::BinaryGame:         // Hyunwoo Lee (2nd)
            inv.addItem(Item("KeyPiece", "탈출 열쇠의 조각. 회로처럼 얇은 빛이 흐른다.", 0));
            inv.addItem(Item("SeungHyeonPass",
                "A205의 SeungHyeon Yoon 교수님에게 도전할 수 있는 증표.", 0));
            std::cout << "획득: " << term::item("KeyPiece")
                      << ", " << term::item("SeungHyeonPass") << ".\n";
            break;
        case MissionType::DataStructureQuiz:  // SeungHyeon Yoon (3rd)
            inv.addItem(Item("KeyPiece", "탈출 열쇠의 마지막 조각. 이제 거의 완성된 것 같다.", 0));
            std::cout << "획득: " << term::item("KeyPiece")
                      << ". 조각 3개가 모이면 " << term::command("combine")
                      << "으로 열쇠를 완성하세요.\n";
            break;
        default:
            break;  // Final quiz drops nothing.
    }
}

// Merge three key pieces into a single Key (needed for the final mission).
void Game::combineKeyPieces() {
    Inventory& inv = player.getInventory();
    if (inv.findItem("Key") != nullptr) {
        std::cout << "이미 " << term::item("Key") << "를 가지고 있습니다.\n";
        return;
    }
    int pieces = inv.countItem("KeyPiece");
    if (pieces < 3) {
        std::cout << "현재 "
                  << term::color(term::Yellow, std::to_string(pieces) + "/3")
                  << "개의 열쇠 조각을 모았습니다. 교수님들의 시험을 더 통과해야 합니다.\n";
        return;
    }
    inv.removeItem("KeyPiece");
    inv.removeItem("KeyPiece");
    inv.removeItem("KeyPiece");
    inv.addItem(Item("Key",
        "탈출문을 여는 완성된 열쇠. 마지막 미션으로 가는 증표다.", 0));
    std::cout << term::color(term::Green, "열쇠 조각 3개가 하나로 맞물리며 ")
              << term::item("Key") << "!\n";
}

// Show the order in which the professors must be defeated (needs the item).
void Game::showTimetable() {
    if (player.getInventory().findItem("Timetable") == nullptr) {
        std::cout << term::item("Timetable") << "이 없습니다. "
                  << term::room("Library") << "에서 찾아 "
                  << term::command("take Timetable") << "로 챙기세요.\n";
        return;
    }
    printRule("교수님 시간표");
    std::cout << "소문에 따르면 이 순서로 도전해야 문이 열린다고 합니다:\n";
    std::cout << "  1. " << term::color(term::Magenta, "George")
              << "          (" << term::room("C404") << ")\n";
    std::cout << "  2. " << term::color(term::Magenta, "Hyunwoo Lee")
              << "     (" << term::room("IoT Laboratory") << ")\n";
    std::cout << "  3. " << term::color(term::Magenta, "SeungHyeon Yoon")
              << " (" << term::room("A205") << ")\n";
    std::cout << "그다음 " << term::command("combine")
              << "으로 열쇠를 완성하고, " << term::room("Bus Station")
              << "에서 " << term::color(term::Magenta, "EunJeong Kim")
              << " 교수님의 마지막 시험을 마주하세요.\n";
}

// -----------------------------------------------------------------------------
// Cafe STAY shop
// -----------------------------------------------------------------------------

// List what Cafe STAY sells. Buying is only allowed while standing in the cafe.
void Game::showShop() const {
    const Room* room = dungeon.getRoom(player.getCurrentRoomId());
    if (room == nullptr || room->getName() != "Cafe STAY") {
        std::cout << "상점은 " << term::room("Cafe STAY")
                  << "에 있습니다. 커피 향이 나는 곳으로 돌아오세요.\n";
        return;
    }
    printRule("Cafe STAY 메뉴");
    std::cout << "따뜻한 커피 향이 감도는 휴식처입니다. "
              << "이곳에서 하트를 회복할 수 있습니다.\n";
    for (int i = 0; i < SHOP_GOOD_COUNT; ++i) {
        const ShopGood& g = SHOP_GOODS[i];
        std::cout << "  " << term::item(g.name) << " - "
                  << term::color(term::Yellow, std::to_string(g.price) + "점")
                  << " : "
                  << g.desc << "\n";
    }
    std::cout << "현재 점수: "
              << term::color(term::Yellow, std::to_string(player.getScore())) << "\n";
    std::cout << term::command("buy [item]")
              << "으로 구매하고, " << term::command("use <item>")
              << "으로 사용할 수 있습니다.\n";
}

// Spend score to add a Cafe good to the inventory (only while at Cafe STAY).
void Game::buyItem(const std::string& name) {
    const Room* room = dungeon.getRoom(player.getCurrentRoomId());
    if (room == nullptr || room->getName() != "Cafe STAY") {
        std::cout << "구매는 " << term::room("Cafe STAY") << "에서만 가능합니다.\n";
        return;
    }

    std::string selectedName = name;
    if (selectedName.empty()) {
        printRule("구매할 아이템 선택");
        for (int i = 0; i < SHOP_GOOD_COUNT; ++i) {
            const ShopGood& g = SHOP_GOODS[i];
            std::cout << "  " << term::color(term::Cyan, std::to_string(i + 1) + ")")
                      << " " << term::item(g.name) << " - "
                      << term::color(term::Yellow, std::to_string(g.price) + "점")
                      << " : " << g.desc << "\n";
        }
        std::cout << term::command("번호를 고르세요 (Enter만 누르면 취소): ");

        std::string line;
        std::getline(std::cin, line);
        line = trim(line);
        if (line.empty()) {
            std::cout << term::Dim << "구매를 취소했습니다." << term::Reset << "\n";
            return;
        }

        int choice = 0;
        std::istringstream iss(line);
        if (!(iss >> choice) || choice < 1 || choice > SHOP_GOOD_COUNT) {
            std::cout << term::warning("잘못된 선택입니다.") << "\n";
            return;
        }

        selectedName = SHOP_GOODS[choice - 1].name;
    }

    const ShopGood* good = findShopGood(selectedName);
    if (good == nullptr) {
        std::cout << term::room("Cafe STAY") << "에서는 "
                  << term::item(selectedName) << "을 팔지 않습니다. "
                  << term::command("shop") << "으로 메뉴를 확인하세요.\n";
        return;
    }

    if (!player.spendScore(good->price)) {
        std::cout << term::warning("점수가 부족합니다.")
                  << " 아이템을 구매할 수 없습니다.\n";
        return;
    }
    player.getInventory().addItem(Item(good->name, good->desc, 0));
    std::cout << term::item(good->name) << "을 구매했습니다 "
              << " " << term::color(term::Yellow, "(-" + std::to_string(good->price) + "점)")
              << ". 남은 점수: "
              << term::color(term::Yellow, std::to_string(player.getScore()))
              << "점\n";
}

// Consume a Heart-restoring item from the inventory.
void Game::useItem(const std::string& name) {
    if (name.empty()) {
        std::cout << "무엇을 사용할까요? 예: " << term::command("use Coffee") << "\n";
        return;
    }
    const ShopGood* good = findShopGood(name);
    if (good == nullptr) {
        std::cout << term::item(name) << "은 사용할 수 없습니다.\n";
        return;
    }
    if (player.getInventory().findItem(name) == nullptr) {
        std::cout << term::item(name)
                  << "이 없습니다. " << term::room("Cafe STAY") << "에서 구매하세요.\n";
        return;
    }
    if (player.getHp() >= player.getMaxHp()) {
        std::cout << term::Dim << "하트가 이미 가득 차 있습니다." << term::Reset << "\n";
        return;
    }
    player.getInventory().removeItem(name);
    player.heal(good->heal);
    std::cout << term::item(name)
              << "을 사용했습니다. " << term::color(term::Red, "하트") << "가 회복됩니다.\n";
    player.printStatus();
}

// -----------------------------------------------------------------------------
// Room-specific perks
// -----------------------------------------------------------------------------

void Game::libraryHint() const {
    std::cout << term::Bold << term::Yellow
              << "(도서관) 사서가 낮은 목소리로 속삭입니다:"
              << term::Reset << "\n"
              << "  • " << term::room("A205")
              << ": 자료구조 퀴즈. LIFO를 모르면 위험합니다.\n"
              << "  • " << term::room("IoT Laboratory")
              << ": Hyunwoo Lee가 이진수 문제를 냅니다. 십진수를 이진수로 바꿔야 통과할 수 있습니다.\n"
              << "  • " << term::room("C404")
              << ": 영어 단어의 함정이 기다립니다.\n"
              << "  • " << term::room("Bus Station")
              << ": 켄텍을 떠나기 전 마지막 관문입니다.\n";
}

// Preview the C404 vocabulary, but only if the player carries the Vocabulary
// List item picked up in the Library.
void Game::studyVocabulary() {
    if (player.getInventory().findItem("VocabularyList") == nullptr) {
        std::cout << term::item("VocabularyList")
                  << "가 없습니다. " << term::room("Library")
                  << "에서 찾아 " << term::command("take VocabularyList")
                  << "로 챙기세요.\n";
        return;
    }
    printRule("비밀 단어장");
    std::cout << "이 단어들을 외워두세요. "
              << term::color(term::Magenta, "George")
              << "가 " << term::room("C404") << "에서 갑자기 물어볼지도 모릅니다:\n";
    for (int i = 0; i < VOCAB_COUNT; ++i) {
        const VocabQuestion& q = VOCAB_POOL[i];
        std::cout << "  • " << term::item(q.word) << " : "
                  << q.options[q.answer - '1'] << "\n";
    }
}

// -----------------------------------------------------------------------------
// Command dispatch & main loop
// -----------------------------------------------------------------------------

void Game::processCommand(const std::string& line) {
    std::istringstream input(line);
    std::string command;
    input >> command;

    if (command.empty()) return;

    if (command == "help") {
        printHelp();
    } else if (command == "look") {
        look();
    } else if (command == "move") {
        // Everything after "move " is the room name (rooms can have spaces).
        std::string rest;
        std::getline(input, rest);
        moveByRoomName(trim(rest));
    } else if (command == "take") {
        std::string itemName;
        input >> itemName;
        takeItem(itemName);
    } else if (command == "inventory") {
        player.getInventory().print();
    } else if (command == "return") {
        returnToHall();
    } else if (command == "undo") {
        undoMove();
    } else if (command == "event") {
        // First, see if this room has an active monster encounter.
        Room* room = dungeon.getRoom(player.getCurrentRoomId());
        if (room != nullptr && room->getActiveMonster() != nullptr) {
            runEncounter();
        } else {
            processOneEvent();
        }
    } else if (command == "scores") {
        showScores();
    } else if (command == "sortscores") {
        showSortedScores();
    } else if (command == "sortitems") {
        showSortedRoomItems();
    } else if (command == "vocab") {
        studyVocabulary();
    } else if (command == "timetable") {
        showTimetable();
    } else if (command == "combine") {
        combineKeyPieces();
    } else if (command == "shop") {
        showShop();
    } else if (command == "buy") {
        std::string rest;
        std::getline(input, rest);
        buyItem(trim(rest));
    } else if (command == "use") {
        std::string rest;
        std::getline(input, rest);
        useItem(trim(rest));
    } else if (command == "map") {
        showMap();
    } else if (command == "status") {
        player.printStatus();
    } else if (command == "quit") {
        running = false;
    } else {
        std::cout << term::warning("알 수 없는 명령어입니다.")
                  << " " << term::command("help") << "로 가능한 행동을 확인하세요.\n";
    }
}

void Game::run() {
    printBanner();

    // Ask who is playing so their score joins the leaderboard.
    std::cout << term::command("탐험가의 이름을 입력하세요: ");
    std::string name;
    std::getline(std::cin, name);
    name = trim(name);
    if (!name.empty()) player.setName(name);

    std::cout << term::Bold << player.getName()
              << term::Reset << "님, 켄텍 던전에 오신 걸 환영합니다.\n";

    // Show the standings from everyone who has played so far.
    if (!scoreTree.isEmpty()) {
        printRule("현재 명예의 전당");
        scoreTree.printDescending();
    }

    std::cout << "\n무엇을 할지 모르겠다면 " << term::command("help")
              << "를 입력하세요.\n";
    look();

    while (running && !gameCleared) {
        std::cout << "\n" << term::Bold << term::Cyan << "> " << term::Reset;
        std::string line;
        if (!std::getline(std::cin, line)) break;
        processCommand(line);

        // A wraith may ambush between commands; losing all Hearts ends the run.
        maybeRandomEncounter();
        if (!player.isAlive()) {
            std::cout << term::Bold << term::Red
                      << "\n*** GAME OVER -- 하트가 모두 사라졌습니다. ***"
                      << term::Reset << "\n";
            running = false;
        }
    }

    // Record the final score and persist the leaderboard for future runs.
    scoreTree.insert(ScoreRecord(player.getName(), player.getScore()));
    saveScores();

    printRule("최종 상태");
    player.printStatus();
    printRule("최종 랭킹");
    scoreTree.printDescending();

    if (gameCleared) {
        std::cout << "\n" << term::color(term::Green,
                  "켄텍 던전 탈출 성공. 오늘의 모험은 전설로 남았습니다!") << "\n";
    } else if (!player.isAlive()) {
        std::cout << "\n" << term::warning("던전이 또 한 명의 탐험가를 삼켰습니다.")
                  << " 다음 도전에서는 더 멀리 갈 수 있을 거예요.\n";
    } else {
        std::cout << "\n모험을 종료합니다. 다음 탐험에서 만나요.\n";
    }
}
