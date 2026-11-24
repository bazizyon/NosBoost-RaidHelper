#define NOMINMAX
#include <windows.h>

#include <cmath>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "RaidModule.h"
#include "ZoneWarning.h"
#include "EffectCatalog.h"
#include "GroundEffects.h"

namespace {
    constexpr int BossVnum = 2049;
    constexpr int ShoutEffect = 1116;
    constexpr int FreezeEffect = 950;
    constexpr ULONGLONG FreezeAfterMs = 5000;
    constexpr ULONGLONG ZonesBeforeMs = 3000;
    constexpr ULONGLONG RecordBeforeMs = 3000;
    constexpr ULONGLONG RecordAfterMs = 8000;
    constexpr double ZoneRadius = 2.5;
    constexpr int MarkEffect = 4732;
    constexpr int TrailStep = 3;
    constexpr int TrailMarks = 6;
    constexpr uint32_t FirstGuideHandle = 0x7E530000;

    struct Zone {
        long Handle;
        int Effect;
        int X;
        int Y;
        ULONGLONG Seen;
    };

    struct Line {
        ULONGLONG At;
        std::string Text;
    };

    bool WarnEnabled = true;
    bool RecordEnabled = true;
    bool GuideEnabled = true;

    struct Mark {
        uint32_t Handle;
        int X;
        int Y;
        ULONGLONG Spawned;
    };
    std::vector<Mark> Marks;

    std::mutex Lock;
    long BossId = -1;
    ULONGLONG ShoutAt = 0;
    bool PhaseOver = true;
    std::vector<Zone> Zones;
    std::deque<Line> Recent;
    std::vector<Line> Recording;
    bool Recording_ = false;
    int LastMeX = -1, LastMeY = -1;

    std::vector<std::string> Split(const char* Text) {
        std::vector<std::string> Out;
        std::istringstream Stream(Text);
        std::string Token;
        while (Stream >> Token) Out.push_back(Token);
        return Out;
    }

    int ToInt(const std::string& Text, const int Fallback = -1) {
        try { return std::stoi(Text); } catch (...) { return Fallback; }
    }

    long ToLong(const std::string& Text) {
        try { return std::stol(Text); } catch (...) { return -1; }
    }

    bool Noisy(const char* Packet) {
        static const char* Skipped[] = {"su ", "st ", "pst ", "rc ", "dm ", "stat ", "cond ", "eff 1 ", "say ", "sayt ",
                                        "sayitemt ", "pairy ", "bf_e ", "rboss ", "raid ", "ncif ", "gidx "};
        for (const char* Prefix : Skipped) {
            if (std::strncmp(Packet, Prefix, std::strlen(Prefix)) == 0) return true;
        }
        return false;
    }

    std::filesystem::path LogPath() {
        wchar_t Exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, Exe, MAX_PATH);
        return std::filesystem::path(Exe).parent_path() / L"mods" / L"RaidHelper" / L"glacerus-zones.log";
    }

    void ResetMap() {
        BossId = -1;
        ShoutAt = 0;
        PhaseOver = true;
        Zones.clear();
        Recent.clear();
    }

    void OnPacket(const char* Packet) {
        const ULONGLONG Now = GetTickCount64();
        std::lock_guard Guard(Lock);
        if (RecordEnabled && BossId >= 0 && !Noisy(Packet)) {
            if (Recording_) {
                Recording.push_back({Now, Packet});
            } else {
                Recent.push_back({Now, Packet});
                while (!Recent.empty() && Now - Recent.front().At > RecordBeforeMs) Recent.pop_front();
            }
        }

        if (std::strncmp(Packet, "c_map ", 6) == 0) {
            ResetMap();
            return;
        }
        if (std::strncmp(Packet, "in 3 ", 5) == 0) {
            const auto Fields = Split(Packet);
            if (Fields.size() > 3 && ToInt(Fields[2]) == BossVnum) BossId = ToLong(Fields[3]);
            return;
        }
        if (BossId < 0) return;

        if (std::strncmp(Packet, "eff_g ", 6) == 0) {
            const auto Fields = Split(Packet);
            if (Fields.size() < 6) return;
            const long Handle = ToLong(Fields[2]);
            std::erase_if(Zones, [&](const Zone& Old) { return Old.Handle == Handle; });
            if (ToInt(Fields[5], 0) == 0) {
                Zones.push_back({Handle, ToInt(Fields[1]), ToInt(Fields[3]), ToInt(Fields[4]), Now});
            }
            return;
        }
        if (std::strncmp(Packet, "guri 19 3 ", 10) == 0) {
            const auto Fields = Split(Packet);
            if (Fields.size() < 5 || ToLong(Fields[3]) != BossId) return;
            const int Effect = ToInt(Fields[4]);
            if (Effect == ShoutEffect) {
                ShoutAt = Now;
                PhaseOver = false;
                std::erase_if(Zones, [&](const Zone& Old) { return Now - Old.Seen > ZonesBeforeMs; });
                if (RecordEnabled && !Recording_) {
                    Recording_ = true;
                    Recording.assign(Recent.begin(), Recent.end());
                    Recent.clear();
                }
            } else if (Effect == FreezeEffect) {
                PhaseOver = true;
            }
        }
    }

    const wchar_t* Direction(const int Dx, const int Dy) {
        static const wchar_t* Names[] = {L"right", L"down-right", L"down", L"down-left",
                                         L"left", L"up-left", L"up", L"up-right"};
        const double Angle = std::atan2(static_cast<double>(Dy), static_cast<double>(Dx));
        int Sector = static_cast<int>(std::lround(Angle / (3.14159265358979 / 4)));
        Sector = (Sector + 8) % 8;
        return Names[Sector];
    }

    void FlushRecording(const ULONGLONG Start) {
        std::error_code Error;
        std::filesystem::create_directories(LogPath().parent_path(), Error);
        std::ofstream File(LogPath(), std::ios::app | std::ios::binary);
        if (!File) return;
        SYSTEMTIME Time;
        GetLocalTime(&Time);
        char Stamp[64];
        std::snprintf(Stamp, sizeof(Stamp), "%04d-%02d-%02d %02d:%02d:%02d", Time.wYear, Time.wMonth, Time.wDay,
                      Time.wHour, Time.wMinute, Time.wSecond);
        File << "=== zone phase " << Stamp << "\n";
        for (const Line& Entry : Recording) {
            File << static_cast<long long>(Entry.At) - static_cast<long long>(Start) << "\t" << Entry.Text << "\n";
        }
    }

    void ClearMarks() {
        for (const Mark& Entry : Marks) GroundEffects::Remove(Entry.Handle);
        Marks.clear();
    }

    void ShowWay(const int FromX, const int FromY, const int ToX, const int ToY) {
        if (!GuideEnabled || !GroundEffects::Ready()) {
            ClearMarks();
            return;
        }
        std::vector<std::pair<int, int>> Wanted{{ToX, ToY}};
        const double Length = std::hypot(ToX - FromX, ToY - FromY);
        for (int i = 1; i <= TrailMarks && i * TrailStep < Length - ZoneRadius; i++) {
            const double Part = i * TrailStep / Length;
            Wanted.emplace_back(static_cast<int>(std::lround(FromX + (ToX - FromX) * Part)),
                                static_cast<int>(std::lround(FromY + (ToY - FromY) * Part)));
        }
        const ULONGLONG Now = GetTickCount64();
        while (Marks.size() > Wanted.size()) {
            GroundEffects::Remove(Marks.back().Handle);
            Marks.pop_back();
        }
        const uint32_t Life = EffectCatalog::DurationMs(MarkEffect);
        for (size_t i = 0; i < Wanted.size(); i++) {
            const auto [X, Y] = Wanted[i];
            if (i == Marks.size()) {
                Marks.push_back({FirstGuideHandle + static_cast<uint32_t>(i), X, Y, Now});
                GroundEffects::Spawn(Marks[i].Handle, MarkEffect, X, Y);
                continue;
            }
            Mark& Entry = Marks[i];
            if (Entry.X != X || Entry.Y != Y || (Life > 0 && Now - Entry.Spawned >= Life)) {
                GroundEffects::Remove(Entry.Handle);
                Entry = {Entry.Handle, X, Y, Now};
                GroundEffects::Spawn(Entry.Handle, MarkEffect, X, Y);
            }
        }
    }

    void Tick(const ModHost* Host, TLBSWidget* Root, const TickContext& Context) {
        const ULONGLONG Now = GetTickCount64();
        std::vector<Zone> Shown;
        ULONGLONG Start = 0;
        bool Active = false;
        {
            std::lock_guard Guard(Lock);
            if (Recording_ && ShoutAt) {
                if (Context.playerX != LastMeX || Context.playerY != LastMeY) {
                    LastMeX = Context.playerX;
                    LastMeY = Context.playerY;
                    Recording.push_back({Now, "me " + std::to_string(LastMeX) + " " + std::to_string(LastMeY)});
                }
                if (Now - ShoutAt > RecordAfterMs) {
                    Recording_ = false;
                    FlushRecording(ShoutAt);
                    Recording.clear();
                }
            }
            if (!PhaseOver && Now - ShoutAt > FreezeAfterMs + 500) PhaseOver = true;
            Active = !PhaseOver && ShoutAt;
            if (Active) {
                Shown = Zones;
                Start = ShoutAt;
            }
        }
        if (!Active || !Context.isPlayerLoaded) {
            ZoneWarning::Hide();
            ClearMarks();
            return;
        }

        const ULONGLONG Elapsed = Now - Start;
        const int SecondsLeft = Elapsed >= FreezeAfterMs ? 0 : static_cast<int>((FreezeAfterMs - Elapsed + 999) / 1000);
        const std::wstring Left = L" (" + std::to_wstring(SecondsLeft) + L" s)";
        if (Shown.empty()) {
            ClearMarks();
            if (WarnEnabled) ZoneWarning::Show(Host, Root, L"Get into a zone!", L"Zone positions not known yet" + Left);
            return;
        }
        const Zone* Nearest = nullptr;
        double Best = 1e9;
        for (const Zone& Candidate : Shown) {
            const double Distance = std::hypot(Candidate.X - Context.playerX, Candidate.Y - Context.playerY);
            if (Distance < Best) {
                Best = Distance;
                Nearest = &Candidate;
            }
        }
        if (Best <= ZoneRadius) {
            ZoneWarning::Hide();
            ClearMarks();
            return;
        }
        ShowWay(Context.playerX, Context.playerY, Nearest->X, Nearest->Y);
        if (!WarnEnabled) return;
        const int Cells = static_cast<int>(std::lround(Best));
        ZoneWarning::Show(Host, Root, L"You are not in a zone!",
                          L"Nearest zone: " + std::to_wstring(Cells) + (Cells == 1 ? L" cell " : L" cells ")
                          + Direction(Nearest->X - Context.playerX, Nearest->Y - Context.playerY) + Left);
    }

    void Remove() {
        std::lock_guard Guard(Lock);
        if (Recording_ && ShoutAt) FlushRecording(ShoutAt);
        Recording_ = false;
        Recording.clear();
        ResetMap();
        ClearMarks();
    }

    Raids::Module Glacerus{
        L"Glacerus",
        {
            {L"Zone warning", L"GlacerusZoneWarning", &WarnEnabled, {
                L"Zone warning",
                L"When Glacerus opens the zones, a flashing warning at the",
                L"top of the screen tells you if you are outside every zone,",
                L"and how far and which way the nearest one is. Anyone",
                L"outside a zone is frozen about 5 seconds after the shout.",
            }},
            {L"Show the way", L"GlacerusGuide", &GuideEnabled, {
                L"Show the way",
                L"Marks the nearest zone on the ground and lays a",
                L"trail of marks from you to it while the zones are",
                L"open.",
            }},
            {L"Save zone phases", L"GlacerusRecord", &RecordEnabled, {
                L"Save zone phases",
                L"Writes the packets around each zone phase to",
                L"mods\\RaidHelper\\glacerus-zones.log, so the zone",
                L"positions can be learned. Experimental.",
            }},
        },
        &OnPacket,
        &Tick,
        &Remove,
    };
}

namespace Raids {
    Module* GlacerusModule() {
        return &Glacerus;
    }
}
