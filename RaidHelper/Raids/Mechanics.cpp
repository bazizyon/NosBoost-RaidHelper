#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "Mechanics.h"
#include "RaidModule.h"
#include "ZoneWarning.h"

namespace Mechanics {
    bool KertosWarnings = true;
}

namespace {
    enum class Trigger { Say, Ground, BuffOnMe, Guri };
    enum class Center { None, Boss, Mark };

    struct Rule {
        int Boss;
        Trigger Kind;
        int Id;
        int Ms;
        Center From;
        int Radius;
        const wchar_t* Title;
        const wchar_t* Detail;
    };

    const std::vector<Rule> Rules = {
        {1044, Trigger::Say, 2008, 3500, Center::Boss, 11, L"Spider web!", L"Takes 40% HP and webs everyone within 11 cells of Valakus"},
        {1046, Trigger::Say, 2009, 2000, Center::None, 0, L"Storm of Rage!", L"Kertos hits 4 cells around his target: spread out"},
        {1058, Trigger::Say, 2010, 2000, Center::Boss, 7, L"Lava eruption!", L"Knocks back 5 cells everyone within 7 cells of Grenigas"},
        {3124, Trigger::Ground, 616, 2000, Center::Boss, 9, L"Blast around Paimon!", L"It takes 90% HP within 9 cells of Paimon"},
        {2722, Trigger::Ground, 616, 2000, Center::Boss, 9, L"Blast around Paimon!", L"It takes 90% HP within 9 cells of Paimon"},
        {3029, Trigger::Ground, 7657, 3500, Center::None, 0, L"Soul Devourer!", L"Stand next to a Light Obelisk or lose 80% HP"},
        {3029, Trigger::BuffOnMe, 760, 5000, Center::None, 0, L"Body Bomb on you!", L"Get 3+ cells away from everyone before it explodes"},
        {3028, Trigger::BuffOnMe, 769, 60000, Center::None, 0, L"Beast King's Curse", L"You are the target of Carno's Bite and slowed for 60 s"},
        {2034, Trigger::Ground, 4431, 1500, Center::Mark, 4, L"Draco is landing!", L"Landing kills within 4 cells of where he lands"},
        {2034, Trigger::Guri, 1719, 1000, Center::None, 0, L"Dragon's Breath!", L"Hits 4 cells around Draco's target"},
        {3140, Trigger::Say, 2543, 5000, Center::None, 0, L"Icy attack in 5 s!", L"Go to a Paragivre or drink a Draconic Healing Potion"},
        {3140, Trigger::BuffOnMe, 971, 10000, Center::None, 0, L"Bitter Cold", L"Drink an Anti-cold Potion now"},
        {3217, Trigger::BuffOnMe, 963, 30000, Center::None, 0, L"Poisoned!", L"Drink an Antipoison Potion"},
        {3217, Trigger::BuffOnMe, 965, 30000, Center::None, 0, L"Fog of Fear", L"Use a Zombie Dragon Energy (monsters drop it), or you drop to 1 HP when it ends"},
        {1540, Trigger::BuffOnMe, 4086, 30000, Center::None, 0, L"Ensnared!", L"Wait for a player with weedkiller to free you"},
        {1540, Trigger::BuffOnMe, 4108, 30000, Center::None, 0, L"You have weedkiller", L"Walk to the ensnared players to free them"},
        {1540, Trigger::BuffOnMe, 4107, 30000, Center::None, 0, L"You have weedkiller", L"Walk to the ensnared players to free them"},
        {1540, Trigger::BuffOnMe, 4087, 19000, Center::None, 0, L"Water prison!", L"Allies must hit the prison 8 times to free you"},
    };

    struct Group {
        const wchar_t* Name;
        std::vector<int> Bosses;
        bool Enabled = true;
        const wchar_t* Help;
    };

    std::vector<Group> Groups = {
        {L"Valakus", {1044}, true, L"Countdown before the spider web, with how far you are from Valakus."},
        {L"Grenigas", {1058}, true, L"Countdown before the lava eruption, with how far you are from Grenigas."},
        {L"Draco", {2034}, true, L"Countdown before Draco lands and before his breath."},
        {L"Paimon", {3124, 2722}, true, L"Countdown before the blast around Paimon, with how far you are from him."},
        {L"Belial", {3029}, true, L"Countdown to get to a Light Obelisk before Soul Devourer, and a warning when you carry the Body Bomb."},
        {L"Carno", {3028}, true, L"A warning while Carno's curse makes you his Bite target."},
        {L"Valehir", {3217}, true, L"Warnings for the poison and Fog of Fear on you."},
        {L"Alzanor", {3140}, true, L"Countdown before the icy attack, and a warning for Bitter Cold."},
        {L"Pollutus", {1540}, true, L"Warnings when you are ensnared, carry weedkiller or are in a water prison."},
    };

    bool Enabled(const int Boss) {
        if (Boss == 1046) return Mechanics::KertosWarnings;
        for (const Group& Entry : Groups) {
            if (std::find(Entry.Bosses.begin(), Entry.Bosses.end(), Boss) != Entry.Bosses.end()) return Entry.Enabled;
        }
        return false;
    }

    struct Active {
        const Rule* Source;
        ULONGLONG Until;
        int X, Y;
    };

    std::mutex Lock;
    std::map<long, int> BossVnum;
    std::map<long, std::pair<int, int>> Where;
    long Me = 0;
    std::vector<Active> Warnings;
    bool Shown = false;

    bool BossHere(const int Vnum, long* Id) {
        for (const auto& [Key, Value] : BossVnum) {
            if (Value == Vnum) {
                if (Id) *Id = Key;
                return true;
            }
        }
        return false;
    }

    void Start(const Rule& Source, const int X, const int Y) {
        const ULONGLONG Until = GetTickCount64() + static_cast<ULONGLONG>(Source.Ms);
        for (Active& Entry : Warnings) {
            if (Entry.Source == &Source) {
                Entry = {&Source, Until, X, Y};
                return;
            }
        }
        Warnings.push_back({&Source, Until, X, Y});
    }

    void Fire(const Trigger Kind, const int Id, const int MarkX, const int MarkY) {
        for (const Rule& Entry : Rules) {
            if (Entry.Kind != Kind || Entry.Id != Id || !Enabled(Entry.Boss)) continue;
            long Boss = 0;
            if (!BossHere(Entry.Boss, &Boss)) continue;
            int X = MarkX, Y = MarkY;
            if (Entry.From == Center::Boss) {
                const auto It = Where.find(Boss);
                if (It == Where.end()) continue;
                X = It->second.first;
                Y = It->second.second;
            }
            Start(Entry, X, Y);
        }
    }

    void EndBuff(const int Card) {
        std::erase_if(Warnings, [&](const Active& Entry) {
            return Entry.Source->Kind == Trigger::BuffOnMe && Entry.Source->Id == Card;
        });
    }

    void MechanicsPacket(const char* Packet) {
        std::lock_guard Guard(Lock);
        int A = 0, B = 0, C = 0, D = 0;
        long Id = 0;
        if (std::strncmp(Packet, "c_map ", 6) == 0) {
            BossVnum.clear();
            Where.clear();
            Warnings.clear();
        } else if (std::strncmp(Packet, "at ", 3) == 0) {
            std::sscanf(Packet, "at %ld", &Me);
        } else if (std::sscanf(Packet, "in 3 %d %ld %d %d", &A, &Id, &B, &C) == 4) {
            if (Enabled(A) || A == 1046) {
                BossVnum[Id] = A;
                Where[Id] = {B, C};
            }
        } else if (std::sscanf(Packet, "mv 3 %ld %d %d", &Id, &B, &C) == 3) {
            const auto It = Where.find(Id);
            if (It != Where.end()) It->second = {B, C};
        } else if (std::sscanf(Packet, "out 3 %ld", &Id) == 1) {
            BossVnum.erase(Id);
            Where.erase(Id);
        } else if (std::sscanf(Packet, "sayi %d %ld %d %d", &A, &Id, &B, &C) == 4 && A == 3 && BossVnum.count(Id)) {
            Fire(Trigger::Say, C, 0, 0);
        } else if (std::sscanf(Packet, "eff_g %d %ld %d %d %d", &A, &Id, &B, &C, &D) == 5 && D == 0) {
            Fire(Trigger::Ground, A, B, C);
        } else if (std::sscanf(Packet, "guri 19 3 %ld %d", &Id, &A) == 2 && BossVnum.count(Id)) {
            Fire(Trigger::Guri, A, 0, 0);
        } else if (std::strncmp(Packet, "bf 1 ", 5) == 0) {
            int Card = 0, Left = 0;
            if (std::sscanf(Packet, "bf 1 %ld %*d.%d.%d", &Id, &Card, &Left) == 3 && Id == Me && Me) {
                if (Left > 0) Fire(Trigger::BuffOnMe, Card, 0, 0);
                else EndBuff(Card);
            }
        }
    }

    void MechanicsTick(const ModHost* Host, TLBSWidget* Root, const TickContext& Context) {
        std::wstring Title, Detail;
        {
            std::lock_guard Guard(Lock);
            const ULONGLONG Now = GetTickCount64();
            std::erase_if(Warnings, [&](const Active& Entry) { return Now >= Entry.Until; });
            if (!Warnings.empty() && Context.isPlayerLoaded) {
                const Active& Next = *std::min_element(Warnings.begin(), Warnings.end(),
                    [](const Active& L, const Active& R) { return L.Until < R.Until; });
                const Rule& Source = *Next.Source;
                const int Seconds = static_cast<int>((Next.Until - Now + 999) / 1000);
                Title = Source.Title;
                Detail = Source.Detail;
                if (Source.Kind != Trigger::BuffOnMe || Source.Ms <= 20000) Detail += L"  (" + std::to_wstring(Seconds) + L" s)";
                if (Source.Radius > 0 && Context.playerX >= 0) {
                    const int Cells = std::max(std::abs(Context.playerX - Next.X), std::abs(Context.playerY - Next.Y));
                    Detail += Cells <= Source.Radius
                        ? L"  - you are " + std::to_wstring(Cells) + L" cells away: move " + std::to_wstring(Source.Radius + 1 - Cells) + L" more!"
                        : L"  - you are safe (" + std::to_wstring(Cells) + L" cells)";
                }
            }
        }
        if (!Title.empty()) {
            ZoneWarning::Show(Host, Root, Title, Detail);
            Shown = true;
        } else if (Shown) {
            ZoneWarning::Hide();
            Shown = false;
        }
    }

    void MechanicsRemove() {
        std::lock_guard Guard(Lock);
        Warnings.clear();
        Shown = false;
    }

    std::vector<Raids::Module> Modules;
}

namespace Raids {
    std::vector<Module*> MechanicModules() {
        if (Modules.empty()) {
            static std::vector<std::wstring> Keys;
            Keys.reserve(Groups.size());
            Modules.reserve(Groups.size());
            for (size_t i = 0; i < Groups.size(); ++i) {
                Group& Entry = Groups[i];
                Keys.push_back(std::wstring(Entry.Name) + L"Warnings");
                Module Made{Entry.Name, {{L"Warnings", Keys.back().c_str(), &Entry.Enabled, {L"Warnings", Entry.Help}}},
                            i == 0 ? &MechanicsPacket : nullptr, i == 0 ? &MechanicsTick : nullptr, i == 0 ? &MechanicsRemove : nullptr};
                Modules.push_back(std::move(Made));
            }
        }
        std::vector<Module*> List;
        for (Module& Entry : Modules) List.push_back(&Entry);
        return List;
    }
}
