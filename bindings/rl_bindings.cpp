//
// RL-focused Python bindings for sts_lightspeed
// Exposes BattleContext, GameAction, Action, and related types
// needed for step-by-step RL agent interaction.
//

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/stl_bind.h>
#include <pybind11/numpy.h>

#include <sstream>
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "combat/BattleContext.h"
#include "combat/CardInstance.h"
#include "combat/CardManager.h"
#include "combat/Monster.h"
#include "combat/MonsterGroup.h"
#include "constants/MonsterStatusEffects.h"
#include "constants/Events.h"
#include "combat/Player.h"
#include "combat/InputState.h"
#include "game/GameContext.h"
#include "game/Shop.h"
#include "sim/search/Action.h"
#include "sim/search/GameAction.h"
#include "sim/PrintHelpers.h"

namespace py = pybind11;
using namespace sts;

namespace {

    float playerStatusValue(const Player &p, PlayerStatus s) {
        auto it = p.statusMap.find(s);
        return it != p.statusMap.end() ? static_cast<float>(it->second) : 0.0f;
    }

    float monsterStatusValue(const Monster &m, MonsterStatus s) {
        return static_cast<float>(m.getStatusInternal(s));
    }

    void appendInt(std::string &out, int value) {
        const auto v = static_cast<std::int32_t>(value);
        out.append(reinterpret_cast<const char*>(&v), sizeof(v));
    }

    void appendFloat(std::string &out, float v) {
        out.append(reinterpret_cast<const char*>(&v), sizeof(v));
    }

    void appendCard(std::string &out, const CardInstance &c) {
        appendInt(out, static_cast<int>(c.id));
        appendInt(out, c.upgraded ? 1 : 0);
        appendInt(out, c.costForTurn);
        appendInt(out, c.retain ? 1 : 0);
    }

    template <typename It>
    void appendPile(std::string &out, It begin, It end) {
        appendInt(out, static_cast<int>(std::distance(begin, end)));
        for (auto it = begin; it != end; ++it) {
            appendCard(out, *it);
        }
    }

    // Only Discovery and Codex fill cardSelectInfo.cards; for every other task
    // the array holds leftovers from an earlier select.
    bool selectHasOfferedCards(const CardSelectInfo &info) {
        return info.cardSelectTask == CardSelectTask::DISCOVERY
            || info.cardSelectTask == CardSelectTask::CODEX;
    }

}

void init_rl_bindings(py::module_ &m) {

    // ============================
    // Potion enum
    // ============================
    py::enum_<Potion>(m, "Potion")
        .value("INVALID", Potion::INVALID)
        .value("EMPTY_POTION_SLOT", Potion::EMPTY_POTION_SLOT)
        .value("AMBROSIA", Potion::AMBROSIA)
        .value("ANCIENT_POTION", Potion::ANCIENT_POTION)
        .value("ATTACK_POTION", Potion::ATTACK_POTION)
        .value("BLESSING_OF_THE_FORGE", Potion::BLESSING_OF_THE_FORGE)
        .value("BLOCK_POTION", Potion::BLOCK_POTION)
        .value("BLOOD_POTION", Potion::BLOOD_POTION)
        .value("BOTTLED_MIRACLE", Potion::BOTTLED_MIRACLE)
        .value("COLORLESS_POTION", Potion::COLORLESS_POTION)
        .value("CULTIST_POTION", Potion::CULTIST_POTION)
        .value("CUNNING_POTION", Potion::CUNNING_POTION)
        .value("DEXTERITY_POTION", Potion::DEXTERITY_POTION)
        .value("DISTILLED_CHAOS", Potion::DISTILLED_CHAOS)
        .value("DUPLICATION_POTION", Potion::DUPLICATION_POTION)
        .value("ELIXIR_POTION", Potion::ELIXIR_POTION)
        .value("ENERGY_POTION", Potion::ENERGY_POTION)
        .value("ENTROPIC_BREW", Potion::ENTROPIC_BREW)
        .value("ESSENCE_OF_DARKNESS", Potion::ESSENCE_OF_DARKNESS)
        .value("ESSENCE_OF_STEEL", Potion::ESSENCE_OF_STEEL)
        .value("EXPLOSIVE_POTION", Potion::EXPLOSIVE_POTION)
        .value("FAIRY_POTION", Potion::FAIRY_POTION)
        .value("FEAR_POTION", Potion::FEAR_POTION)
        .value("FIRE_POTION", Potion::FIRE_POTION)
        .value("FLEX_POTION", Potion::FLEX_POTION)
        .value("FOCUS_POTION", Potion::FOCUS_POTION)
        .value("FRUIT_JUICE", Potion::FRUIT_JUICE)
        .value("GAMBLERS_BREW", Potion::GAMBLERS_BREW)
        .value("GHOST_IN_A_JAR", Potion::GHOST_IN_A_JAR)
        .value("HEART_OF_IRON", Potion::HEART_OF_IRON)
        .value("LIQUID_BRONZE", Potion::LIQUID_BRONZE)
        .value("LIQUID_MEMORIES", Potion::LIQUID_MEMORIES)
        .value("POISON_POTION", Potion::POISON_POTION)
        .value("POTION_OF_CAPACITY", Potion::POTION_OF_CAPACITY)
        .value("POWER_POTION", Potion::POWER_POTION)
        .value("REGEN_POTION", Potion::REGEN_POTION)
        .value("SKILL_POTION", Potion::SKILL_POTION)
        .value("SMOKE_BOMB", Potion::SMOKE_BOMB)
        .value("SNECKO_OIL", Potion::SNECKO_OIL)
        .value("SPEED_POTION", Potion::SPEED_POTION)
        .value("STANCE_POTION", Potion::STANCE_POTION)
        .value("STRENGTH_POTION", Potion::STRENGTH_POTION)
        .value("SWIFT_POTION", Potion::SWIFT_POTION)
        .value("WEAK_POTION", Potion::WEAK_POTION);

    // ============================
    // InputState enum
    // ============================
    py::enum_<InputState>(m, "InputState")
        .value("EXECUTING_ACTIONS", InputState::EXECUTING_ACTIONS)
        .value("PLAYER_NORMAL", InputState::PLAYER_NORMAL)
        .value("CARD_SELECT", InputState::CARD_SELECT)
        .value("CHOOSE_STANCE_ACTION", InputState::CHOOSE_STANCE_ACTION)
        .value("CHOOSE_EXHAUST_POTION_CARDS", InputState::CHOOSE_EXHAUST_POTION_CARDS)
        .value("CHOOSE_GAMBLING_CARDS", InputState::CHOOSE_GAMBLING_CARDS)
        .value("CHOOSE_DISCARD_CARDS", InputState::CHOOSE_DISCARD_CARDS)
        .value("SCRY", InputState::SCRY);

    // ============================
    // Outcome enum (battle-level)
    // ============================
    py::enum_<Outcome>(m, "BattleOutcome")
        .value("UNDECIDED", Outcome::UNDECIDED)
        .value("PLAYER_VICTORY", Outcome::PLAYER_VICTORY)
        .value("PLAYER_LOSS", Outcome::PLAYER_LOSS);

    // ============================
    // MonsterId enum
    // ============================
    py::enum_<MonsterId>(m, "MonsterId")
        .value("INVALID", MonsterId::INVALID)
        .value("ACID_SLIME_L", MonsterId::ACID_SLIME_L)
        .value("ACID_SLIME_M", MonsterId::ACID_SLIME_M)
        .value("ACID_SLIME_S", MonsterId::ACID_SLIME_S)
        .value("AWAKENED_ONE", MonsterId::AWAKENED_ONE)
        .value("BEAR", MonsterId::BEAR)
        .value("BLUE_SLAVER", MonsterId::BLUE_SLAVER)
        .value("BOOK_OF_STABBING", MonsterId::BOOK_OF_STABBING)
        .value("BRONZE_AUTOMATON", MonsterId::BRONZE_AUTOMATON)
        .value("BRONZE_ORB", MonsterId::BRONZE_ORB)
        .value("BYRD", MonsterId::BYRD)
        .value("CENTURION", MonsterId::CENTURION)
        .value("CHOSEN", MonsterId::CHOSEN)
        .value("CORRUPT_HEART", MonsterId::CORRUPT_HEART)
        .value("CULTIST", MonsterId::CULTIST)
        .value("DAGGER", MonsterId::DAGGER)
        .value("DARKLING", MonsterId::DARKLING)
        .value("DECA", MonsterId::DECA)
        .value("DONU", MonsterId::DONU)
        .value("EXPLODER", MonsterId::EXPLODER)
        .value("FAT_GREMLIN", MonsterId::FAT_GREMLIN)
        .value("FUNGI_BEAST", MonsterId::FUNGI_BEAST)
        .value("GIANT_HEAD", MonsterId::GIANT_HEAD)
        .value("GREEN_LOUSE", MonsterId::GREEN_LOUSE)
        .value("GREMLIN_LEADER", MonsterId::GREMLIN_LEADER)
        .value("GREMLIN_NOB", MonsterId::GREMLIN_NOB)
        .value("GREMLIN_WIZARD", MonsterId::GREMLIN_WIZARD)
        .value("HEXAGHOST", MonsterId::HEXAGHOST)
        .value("JAW_WORM", MonsterId::JAW_WORM)
        .value("LAGAVULIN", MonsterId::LAGAVULIN)
        .value("LOOTER", MonsterId::LOOTER)
        .value("MAD_GREMLIN", MonsterId::MAD_GREMLIN)
        .value("MUGGER", MonsterId::MUGGER)
        .value("MYSTIC", MonsterId::MYSTIC)
        .value("NEMESIS", MonsterId::NEMESIS)
        .value("ORB_WALKER", MonsterId::ORB_WALKER)
        .value("POINTY", MonsterId::POINTY)
        .value("RED_LOUSE", MonsterId::RED_LOUSE)
        .value("RED_SLAVER", MonsterId::RED_SLAVER)
        .value("REPTOMANCER", MonsterId::REPTOMANCER)
        .value("REPULSOR", MonsterId::REPULSOR)
        .value("ROMEO", MonsterId::ROMEO)
        .value("SENTRY", MonsterId::SENTRY)
        .value("SHELLED_PARASITE", MonsterId::SHELLED_PARASITE)
        .value("SHIELD_GREMLIN", MonsterId::SHIELD_GREMLIN)
        .value("SLIME_BOSS", MonsterId::SLIME_BOSS)
        .value("SNAKE_PLANT", MonsterId::SNAKE_PLANT)
        .value("SNEAKY_GREMLIN", MonsterId::SNEAKY_GREMLIN)
        .value("SNECKO", MonsterId::SNECKO)
        .value("SPHERIC_GUARDIAN", MonsterId::SPHERIC_GUARDIAN)
        .value("SPIKER", MonsterId::SPIKER)
        .value("SPIKE_SLIME_L", MonsterId::SPIKE_SLIME_L)
        .value("SPIKE_SLIME_M", MonsterId::SPIKE_SLIME_M)
        .value("SPIKE_SLIME_S", MonsterId::SPIKE_SLIME_S)
        .value("SPIRE_GROWTH", MonsterId::SPIRE_GROWTH)
        .value("SPIRE_SHIELD", MonsterId::SPIRE_SHIELD)
        .value("SPIRE_SPEAR", MonsterId::SPIRE_SPEAR)
        .value("TASKMASTER", MonsterId::TASKMASTER)
        .value("THE_CHAMP", MonsterId::THE_CHAMP)
        .value("THE_COLLECTOR", MonsterId::THE_COLLECTOR)
        .value("THE_GUARDIAN", MonsterId::THE_GUARDIAN)
        .value("THE_MAW", MonsterId::THE_MAW)
        .value("TIME_EATER", MonsterId::TIME_EATER)
        .value("TORCH_HEAD", MonsterId::TORCH_HEAD)
        .value("TRANSIENT", MonsterId::TRANSIENT)
        .value("WRITHING_MASS", MonsterId::WRITHING_MASS);

    // ============================
    // CardInstance (combat card)
    // ============================
    py::class_<CardInstance>(m, "CardInstance")
        .def_readonly("id", &CardInstance::id)
        .def_readonly("unique_id", &CardInstance::uniqueId)
        .def_readonly("cost", &CardInstance::cost)
        .def_readonly("cost_for_turn", &CardInstance::costForTurn)
        .def_readonly("upgraded", &CardInstance::upgraded)
        .def_readonly("free_to_play_once", &CardInstance::freeToPlayOnce)
        .def_readonly("retain", &CardInstance::retain)
        .def("get_type", &CardInstance::getType)
        .def("get_name", &CardInstance::getName)
        .def("requires_target", &CardInstance::requiresTarget)
        .def("is_x_cost", &CardInstance::isXCost)
        .def("does_exhaust", &CardInstance::doesExhaust)
        .def("__repr__", [](const CardInstance &c) {
            std::string s("<CardInstance ");
            s += c.getName();
            if (c.isUpgraded()) s += '+';
            s += " cost=";
            s += std::to_string(c.costForTurn);
            s += ">";
            return s;
        });

    // ============================
    // Monster
    // ============================
    py::class_<Monster>(m, "Monster")
        .def_readonly("id", &Monster::id)
        .def_readonly("cur_hp", &Monster::curHp)
        .def_readonly("max_hp", &Monster::maxHp)
        .def_readonly("block", &Monster::block)
        .def_readonly("strength", &Monster::strength)
        .def_readonly("vulnerable", &Monster::vulnerable)
        .def_readonly("weak", &Monster::weak)
        .def_readonly("poison", &Monster::poison)
        .def_readonly("artifact", &Monster::artifact)
        .def_readonly("metallicize", &Monster::metallicize)
        .def_readonly("plated_armor", &Monster::platedArmor)
        .def_readonly("regen", &Monster::regen)
        .def("is_alive", &Monster::isAlive)
        .def("is_targetable", &Monster::isTargetable)
        .def("is_half_dead", &Monster::isHalfDead)
        .def("is_escaping", &Monster::isEscaping)
        .def("is_attacking", &Monster::isAttacking)
        .def("is_blocking", &Monster::isBlocking)
        .def("is_buffing", &Monster::isBuffing)
        .def("is_debuffing", &Monster::isDebuffing)
        .def("get_name", &Monster::getName)
        .def("get_move_damage", [](const Monster &m, const BattleContext &bc) {
            return m.getMoveBaseDamage(bc);
        }, "get base damage info for monster's current move")
        .def("get_move_damage_to_player", [](const Monster &m, const BattleContext &bc) {
            const auto d = m.getMoveBaseDamage(bc);
            const int perHit = d.damage > 0 ? m.calculateDamageToPlayer(bc, d.damage) : 0;
            return py::make_tuple(perHit, d.damage > 0 ? static_cast<int>(d.attackCount) : 0);
        }, "(damage per hit, hits) the current move would deal to the player now: the "
           "intent number the game shows (monster Strength / Weak, player Vulnerable, "
           "Intangible, Wrath), before the player's block")
        .def_property_readonly("move_id_int", [](const Monster &m) -> int {
            return static_cast<int>(m.moveHistory[0]);
        }, "current move as integer (MonsterMoveId enum value)")
        .def_property_readonly("prev_move_id_int", [](const Monster &m) -> int {
            return static_cast<int>(m.moveHistory[1]);
        }, "previous move as integer (MonsterMoveId enum value)")
        .def_readonly("misc_info", &Monster::miscInfo,
            "monster-specific integer (mode shift threshold, phase-2 flag, etc.)")
        .def_readonly("unique_power_0", &Monster::uniquePower0,
            "raw unique-power-0 value (semantics depend on monster type)")
        .def_readonly("unique_power_1", &Monster::uniquePower1,
            "raw unique-power-1 value (semantics depend on monster type)")
        .def("has_status", [](const Monster &m, MonsterStatus s) {
            return m.hasStatusInternal(s);
        }, "check if monster has a status effect")
        .def("get_status", [](const Monster &m, MonsterStatus s) {
            return m.getStatusInternal(s);
        }, "get the value of a monster status effect (0 if absent)")
        .def("status_vec", [](const Monster &m, py::array_t<int> status_ids) {
            // Batched getStatusInternal — one Python→C++ crossing for all N
            // queries. Caller passes a numpy int array of MonsterStatus enum
            // values (in any order); we return a float32 array of the same
            // length where out[i] = getStatusInternal(status_ids[i]) cast to
            // float. Boolean normalization is the caller's job.
            auto in = status_ids.unchecked<1>();
            py::array_t<float> out(in.shape(0));
            auto out_buf = out.mutable_unchecked<1>();
            for (ssize_t i = 0; i < in.shape(0); i++) {
                out_buf(i) = monsterStatusValue(m, static_cast<MonsterStatus>(in(i)));
            }
            return out;
        }, py::arg("status_ids"),
           "batched getStatusInternal — returns float32 vector of raw stack/flag values")
        .def("__repr__", [](const Monster &m) {
            std::string s("<Monster ");
            s += m.getName();
            s += " hp=";
            s += std::to_string(m.curHp);
            s += "/";
            s += std::to_string(m.maxHp);
            if (!m.isAlive()) s += " DEAD";
            s += ">";
            return s;
        });

    // DamageInfo
    py::class_<DamageInfo>(m, "DamageInfo")
        .def_readonly("damage", &DamageInfo::damage)
        .def_readonly("attack_count", &DamageInfo::attackCount);

    // ============================
    // Player (combat)
    // ============================
    py::class_<Player>(m, "CombatPlayer")
        .def_readonly("cur_hp", &Player::curHp)
        .def_readonly("max_hp", &Player::maxHp)
        .def_readonly("energy", &Player::energy)
        .def_readonly("block", &Player::block)
        .def_readonly("strength", &Player::strength)
        .def_readonly("dexterity", &Player::dexterity)
        .def_readonly("focus", &Player::focus)
        .def_readonly("artifact", &Player::artifact)
        .def_readonly("energy_per_turn", &Player::energyPerTurn)
        .def_readonly("card_draw_per_turn", &Player::cardDrawPerTurn)
        .def_readonly("cards_played_this_turn", &Player::cardsPlayedThisTurn)
        .def_readonly("attacks_played_this_turn", &Player::attacksPlayedThisTurn)
        .def("get_status", [](const Player &p, PlayerStatus s) {
            auto it = p.statusMap.find(s);
            if (it != p.statusMap.end()) return (int)it->second;
            return 0;
        }, "get the value of a player status effect")
        .def("has_status", [](const Player &p, PlayerStatus s) {
            return p.statusMap.find(s) != p.statusMap.end() && p.statusMap.at(s) != 0;
        }, "check if player has a status effect")
        .def("status_vec", [](const Player &p, py::array_t<int> status_ids) {
            // Batched player-status query — one Python→C++ crossing for all N
            // queries. Caller passes a numpy int array of PlayerStatus enum
            // values; we return a float32 array where out[i] is the stack
            // value (or 0 if absent).
            auto in = status_ids.unchecked<1>();
            py::array_t<float> out(in.shape(0));
            auto out_buf = out.mutable_unchecked<1>();
            for (ssize_t i = 0; i < in.shape(0); i++) {
                out_buf(i) = playerStatusValue(p, static_cast<PlayerStatus>(in(i)));
            }
            return out;
        }, py::arg("status_ids"),
           "batched player status query — returns float32 vector of raw stack values");

    // PlayerStatus enum (partial - key statuses)
    py::enum_<PlayerStatus>(m, "PlayerStatus")
        .value("VULNERABLE", PlayerStatus::VULNERABLE)
        .value("WEAK", PlayerStatus::WEAK)
        .value("FRAIL", PlayerStatus::FRAIL)
        .value("STRENGTH", PlayerStatus::STRENGTH)
        .value("DEXTERITY", PlayerStatus::DEXTERITY)
        .value("INTANGIBLE", PlayerStatus::INTANGIBLE)
        .value("DRAW_REDUCTION", PlayerStatus::DRAW_REDUCTION)
        .value("ENTANGLED", PlayerStatus::ENTANGLED)
        .value("NO_DRAW", PlayerStatus::NO_DRAW)
        .value("BARRICADE", PlayerStatus::BARRICADE)
        .value("CORRUPTION", PlayerStatus::CORRUPTION)
        .value("DOUBLE_TAP", PlayerStatus::DOUBLE_TAP)
        .value("BUFFER", PlayerStatus::BUFFER)
        .value("METALLICIZE", PlayerStatus::METALLICIZE)
        .value("PLATED_ARMOR", PlayerStatus::PLATED_ARMOR)
        .value("THORNS", PlayerStatus::THORNS)
        .value("AFTER_IMAGE", PlayerStatus::AFTER_IMAGE)
        .value("NOXIOUS_FUMES", PlayerStatus::NOXIOUS_FUMES)
        .value("BLUR", PlayerStatus::BLUR)
        .value("RAGE", PlayerStatus::RAGE)
        .value("COMBUST", PlayerStatus::COMBUST)
        .value("RUPTURE", PlayerStatus::RUPTURE)
        .value("BRUTALITY", PlayerStatus::BRUTALITY)
        .value("FEEL_NO_PAIN", PlayerStatus::FEEL_NO_PAIN)
        .value("DARK_EMBRACE", PlayerStatus::DARK_EMBRACE)
        .value("EVOLVE", PlayerStatus::EVOLVE)
        .value("FIRE_BREATHING", PlayerStatus::FIRE_BREATHING)
        .value("JUGGERNAUT", PlayerStatus::JUGGERNAUT)
        .value("FLAME_BARRIER", PlayerStatus::FLAME_BARRIER)
        .value("SADISTIC", PlayerStatus::SADISTIC)
        .value("PEN_NIB", PlayerStatus::PEN_NIB)
        .value("CONFUSED", PlayerStatus::CONFUSED)
        .value("HEX", PlayerStatus::HEX);

    // MonsterStatus enum - all values from MonsterStatusEffects.h
    py::enum_<MonsterStatus>(m, "MonsterStatus")
        .value("ARTIFACT", MonsterStatus::ARTIFACT)
        .value("BLOCK_RETURN", MonsterStatus::BLOCK_RETURN)
        .value("CHOKED", MonsterStatus::CHOKED)
        .value("CORPSE_EXPLOSION", MonsterStatus::CORPSE_EXPLOSION)
        .value("LOCK_ON", MonsterStatus::LOCK_ON)
        .value("MARK", MonsterStatus::MARK)
        .value("METALLICIZE", MonsterStatus::METALLICIZE)
        .value("PLATED_ARMOR", MonsterStatus::PLATED_ARMOR)
        .value("POISON", MonsterStatus::POISON)
        .value("REGEN", MonsterStatus::REGEN)
        .value("SHACKLED", MonsterStatus::SHACKLED)
        .value("STRENGTH", MonsterStatus::STRENGTH)
        .value("VULNERABLE", MonsterStatus::VULNERABLE)
        .value("WEAK", MonsterStatus::WEAK)
        .value("ANGRY", MonsterStatus::ANGRY)
        .value("BEAT_OF_DEATH", MonsterStatus::BEAT_OF_DEATH)
        .value("CURIOSITY", MonsterStatus::CURIOSITY)
        .value("CURL_UP", MonsterStatus::CURL_UP)
        .value("ENRAGE", MonsterStatus::ENRAGE)
        .value("FADING", MonsterStatus::FADING)
        .value("FLIGHT", MonsterStatus::FLIGHT)
        .value("GENERIC_STRENGTH_UP", MonsterStatus::GENERIC_STRENGTH_UP)
        .value("INTANGIBLE", MonsterStatus::INTANGIBLE)
        .value("MALLEABLE", MonsterStatus::MALLEABLE)
        .value("MODE_SHIFT", MonsterStatus::MODE_SHIFT)
        .value("RITUAL", MonsterStatus::RITUAL)
        .value("SLOW", MonsterStatus::SLOW)
        .value("SPORE_CLOUD", MonsterStatus::SPORE_CLOUD)
        .value("THIEVERY", MonsterStatus::THIEVERY)
        .value("THORNS", MonsterStatus::THORNS)
        .value("TIME_WARP", MonsterStatus::TIME_WARP)
        .value("INVINCIBLE", MonsterStatus::INVINCIBLE)
        .value("REACTIVE", MonsterStatus::REACTIVE)
        .value("SHARP_HIDE", MonsterStatus::SHARP_HIDE)
        .value("ASLEEP", MonsterStatus::ASLEEP)
        .value("BARRICADE", MonsterStatus::BARRICADE)
        .value("MINION", MonsterStatus::MINION)
        .value("MINION_LEADER", MonsterStatus::MINION_LEADER)
        .value("PAINFUL_STABS", MonsterStatus::PAINFUL_STABS)
        .value("REGROW", MonsterStatus::REGROW)
        .value("SHIFTING", MonsterStatus::SHIFTING)
        .value("STASIS", MonsterStatus::STASIS);

    // ============================
    // Combat Action (search::Action)
    // ============================
    py::enum_<search::ActionType>(m, "CombatActionType")
        .value("CARD", search::ActionType::CARD)
        .value("POTION", search::ActionType::POTION)
        .value("SINGLE_CARD_SELECT", search::ActionType::SINGLE_CARD_SELECT)
        .value("MULTI_CARD_SELECT", search::ActionType::MULTI_CARD_SELECT)
        .value("END_TURN", search::ActionType::END_TURN);

    py::class_<search::Action>(m, "CombatAction")
        .def(py::init<search::ActionType>())
        .def(py::init<search::ActionType, int>())
        .def(py::init<search::ActionType, int, int>())
        .def("get_action_type", &search::Action::getActionType)
        .def("get_source_idx", &search::Action::getSourceIdx)
        .def("get_target_idx", &search::Action::getTargetIdx)
        .def("is_valid", &search::Action::isValidAction)
        .def("execute", &search::Action::execute)
        .def("__eq__", &search::Action::operator==)
        .def("__repr__", [](const search::Action &a) {
            std::string s("<CombatAction type=");
            switch(a.getActionType()) {
                case search::ActionType::CARD: s += "CARD src=" + std::to_string(a.getSourceIdx()) + " tgt=" + std::to_string(a.getTargetIdx()); break;
                case search::ActionType::POTION: s += "POTION src=" + std::to_string(a.getSourceIdx()) + " tgt=" + std::to_string(a.getTargetIdx()); break;
                case search::ActionType::SINGLE_CARD_SELECT: s += "SINGLE_CARD_SELECT idx=" + std::to_string(a.getSelectIdx()); break;
                case search::ActionType::MULTI_CARD_SELECT: s += "MULTI_CARD_SELECT"; break;
                case search::ActionType::END_TURN: s += "END_TURN"; break;
            }
            s += ">";
            return s;
        });

    // ============================
    // GameAction (non-combat action)
    // ============================
    // ============================
    // GameAction::RewardsActionType enum
    // ============================
    py::enum_<search::GameAction::RewardsActionType>(m, "RewardsActionType")
        .value("CARD", search::GameAction::RewardsActionType::CARD)
        .value("GOLD", search::GameAction::RewardsActionType::GOLD)
        .value("KEY", search::GameAction::RewardsActionType::KEY)
        .value("POTION", search::GameAction::RewardsActionType::POTION)
        .value("RELIC", search::GameAction::RewardsActionType::RELIC)
        .value("CARD_REMOVE", search::GameAction::RewardsActionType::CARD_REMOVE)
        .value("SKIP", search::GameAction::RewardsActionType::SKIP);

    py::class_<search::GameAction>(m, "GameAction")
        .def(py::init<int, int>(), py::arg("idx1"), py::arg("idx2") = 0)
        .def("is_valid", &search::GameAction::isValidAction)
        .def("execute", &search::GameAction::execute)
        .def("get_idx1", &search::GameAction::getIdx1)
        .def("get_idx2", &search::GameAction::getIdx2)
        .def("get_rewards_action_type", &search::GameAction::getRewardsActionType,
            "get the rewards/shop action type (CARD, POTION, RELIC, CARD_REMOVE, SKIP)")
        .def_static("get_all_actions", &search::GameAction::getAllActionsInState,
            "get all valid actions for the current non-combat game state")
        .def("__repr__", [](const search::GameAction &a, const GameContext &gc) {
            std::ostringstream oss;
            a.printDesc(oss, gc);
            return "<GameAction " + oss.str() + ">";
        });

    // ============================
    // Shop
    // ============================
    py::class_<Shop>(m, "Shop")
        .def_property_readonly("cards", [](const Shop &s) {
            return std::vector<Card>(s.cards, s.cards + 7);
        }, "7 cards for sale (INVALID id if sold)")
        .def_property_readonly("relics", [](const Shop &s) {
            return std::vector<RelicId>(s.relics, s.relics + 3);
        }, "3 relics for sale (INVALID if sold)")
        .def_property_readonly("potions", [](const Shop &s) {
            return std::vector<Potion>(s.potions, s.potions + 3);
        }, "3 potions for sale (EMPTY_POTION_SLOT if sold)")
        .def("card_price", [](const Shop &s, int idx) {
            return s.cardPrice(idx);
        }, "price of card at index (-1 if sold)")
        .def("relic_price", [](const Shop &s, int idx) {
            return s.relicPrice(idx);
        }, "price of relic at index (-1 if sold)")
        .def("potion_price", [](const Shop &s, int idx) {
            return s.potionPrice(idx);
        }, "price of potion at index (-1 if sold)")
        .def_readonly("remove_cost", &Shop::removeCost,
            "cost to remove a card (-1 if unavailable)");

    // ============================
    // BattleContext
    // ============================
    py::class_<BattleContext>(m, "BattleContext")
        .def(py::init<>())
        .def(py::init<const BattleContext &>(), "copy constructor")
        .def("__copy__", [](const BattleContext &bc) { return BattleContext(bc); })
        .def("__deepcopy__", [](const BattleContext &bc, py::dict) { return BattleContext(bc); })
        .def("clone", [](const BattleContext &bc) { return BattleContext(bc); },
            "Copy-constructor clone, without copy.deepcopy's memo-dict overhead.")
        .def("init", py::overload_cast<const GameContext&>(&BattleContext::init),
            "initialize battle from a GameContext that is in BATTLE screen state")
        .def("init", py::overload_cast<const GameContext&, MonsterEncounter>(&BattleContext::init),
            "initialize battle from a GameContext with a specific encounter")
        .def("exit_battle", &BattleContext::exitBattle,
            "transfer battle results back to the GameContext")

        // Re-seed all combat RNGs from a single uint64 seed. Used between turns
        // during MCTS rollouts so the search at turn N+1 cannot peek at the
        // exact card draws / monster intent rolls already baked into the
        // snapshot's RNG state. Each of the 6 Random objects gets a distinct
        // derived seed (murmur(seed + i)) so reseeding once doesn't make them
        // correlated.
        .def("reseed_combat_rng", [](BattleContext &bc, std::uint64_t seed) {
            auto mix = [](std::uint64_t x) -> std::uint64_t {
                // 64-bit mixer (splitmix64-style); avoids zero output.
                x += 0x9E3779B97F4A7C15ULL;
                x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
                x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
                x ^= (x >> 31);
                return x == 0 ? 1ULL : x;
            };
            bc.aiRng         = Random(mix(seed + 0));
            bc.cardRandomRng = Random(mix(seed + 1));
            bc.miscRng       = Random(mix(seed + 2));
            bc.monsterHpRng  = Random(mix(seed + 3));
            bc.potionRng     = Random(mix(seed + 4));
            bc.shuffleRng    = Random(mix(seed + 5));
        }, py::arg("seed"),
        "Re-seed all 6 combat RNGs from a single uint64. Changes future random "
        "outcomes only: it does NOT reorder the draw pile, so upcoming draws stay "
        "the real ones until the pile next reshuffles. Hiding hidden information "
        "from search also needs resample_hidden_draw_order, and the committed move "
        "must not share the sampled state.")
        // Fisher-Yates over the part of the draw pile the player can't see the
        // order of. Frozen Eye shows the real order.
        //
        // Secret Technique / Secret Weapon selects list the eligible cards in
        // pile order, and the choice is a pile index. Search picks on the
        // sampled state and the pick is played on the real one, so the k-th
        // eligible card has to be the same card in both. The shuffle therefore
        // keeps the eligible cards in their real relative order (at shuffled
        // positions); everything else moves freely. Seek can pick any card, so
        // under Seek nothing moves.
        .def("resample_hidden_draw_order", [](BattleContext &bc, std::uint64_t seed) -> int {
            if (bc.player.hasRelicRuntime(RelicId::FROZEN_EYE)) {
                return 0;
            }
            bool pinType = false;
            CardType pinnedType = CardType::SKILL;
            if (bc.inputState == InputState::CARD_SELECT) {
                const auto task = bc.cardSelectInfo.cardSelectTask;
                if (task == CardSelectTask::SEEK) {
                    return 0;
                }
                if (task == CardSelectTask::SECRET_TECHNIQUE || task == CardSelectTask::SECRET_WEAPON) {
                    pinType = true;
                    pinnedType = task == CardSelectTask::SECRET_TECHNIQUE ? CardType::SKILL : CardType::ATTACK;
                }
            }
            auto &pile = bc.cards.drawPile;
            const int hidden = static_cast<int>(pile.size()) - bc.cards.knownDrawTopCount;
            std::vector<CardInstance> pinnedInOrder;
            if (pinType) {
                for (int i = 0; i < hidden; ++i) {
                    if (pile[i].getType() == pinnedType) {
                        pinnedInOrder.push_back(pile[i]);
                    }
                }
            }
            std::uint64_t st = seed;
            for (int i = hidden - 1; i > 0; --i) {
                st += 0x9E3779B97F4A7C15ULL;
                std::uint64_t z = st;
                z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
                z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
                z ^= (z >> 31);
                const int j = static_cast<int>(z % static_cast<std::uint64_t>(i + 1));
                CardInstance tmp = pile[i];
                pile[i] = pile[j];
                pile[j] = tmp;
            }
            if (pinType) {
                std::size_t k = 0;
                for (int i = 0; i < hidden; ++i) {
                    if (pile[i].getType() == pinnedType) {
                        pile[i] = pinnedInOrder[k++];
                    }
                }
            }
            return std::max(hidden, 0);
        }, py::arg("seed"),
        "Shuffle the draw-pile cards whose position the player doesn't know, in "
        "place, leaving known top cards (Warcry, Headbutt, rebound) where they are. "
        "Under an open Secret Technique / Secret Weapon select the selectable cards "
        "keep their relative order, so select choices mean the same card on the "
        "real state. Does not touch the RNGs. Returns how many cards were eligible "
        "to move; 0 under Frozen Eye or an open Seek select.")
        .def_property_readonly("known_draw_top_count", [](const BattleContext &bc) {
            return bc.cards.knownDrawTopCount;
        }, "Number of top draw-pile cards whose position the player legitimately knows.")

        // Which card select is pending, and what it offers. input_state only
        // says *a* select is open; search needs to tell a Discovery apart from
        // the Forethought / Secret Technique selects its cards open, or they
        // share a transposition-table node. Both return the empty answer
        // outside a select: cardSelectInfo is stale then, and cardSelectTask
        // is uninitialized before the first select of a combat.
        .def("card_select_task", [](const BattleContext &bc) -> std::string {
            if (bc.inputState != InputState::CARD_SELECT) {
                return "INVALID";
            }
            const int t = static_cast<int>(bc.cardSelectInfo.cardSelectTask);
            constexpr int n = static_cast<int>(sizeof(cardSelectTaskStrings) / sizeof(cardSelectTaskStrings[0]));
            if (t < 0 || t >= n) {
                return "INVALID";
            }
            return cardSelectTaskStrings[t];
        }, "Name of the pending card-select task (e.g. 'DISCOVERY', 'FORETHOUGHT'); "
           "'INVALID' when no select is open.")
        .def("card_select_cards", [](const BattleContext &bc) -> std::vector<int> {
            std::vector<int> out;
            if (bc.inputState != InputState::CARD_SELECT) {
                return out;
            }
            if (selectHasOfferedCards(bc.cardSelectInfo)) {
                for (const auto c : bc.cardSelectInfo.cards) {
                    out.push_back(static_cast<int>(c));
                }
            }
            return out;
        }, "CardId ints offered by the pending Discovery / Codex select; empty for "
           "selects that pick from hand or piles, and when no select is open.")

        // In-combat transposition key in one call. Must partition states exactly
        // as the tuple in sts_rl.gumbel_mcts.state_key does (equal bytes iff
        // equal tuples), not reproduce its layout; tests/test_engine_fast_paths.py
        // checks this. Change both together.
        .def("state_key_bytes", [](const BattleContext &bc,
                                   py::array_t<int> player_status_ids,
                                   py::array_t<int> monster_status_ids) {
            auto plrIds = player_status_ids.unchecked<1>();
            auto monIds = monster_status_ids.unchecked<1>();

            std::string out;
            out.reserve(1024);
            appendInt(out, bc.turn);
            appendInt(out, static_cast<int>(bc.inputState));
            appendInt(out, static_cast<int>(bc.outcome));

            const Player &p = bc.player;
            for (int v : {static_cast<int>(p.curHp), static_cast<int>(p.maxHp),
                          static_cast<int>(p.energy), static_cast<int>(p.block),
                          static_cast<int>(p.strength), static_cast<int>(p.dexterity),
                          static_cast<int>(p.focus), static_cast<int>(p.artifact)}) {
                appendInt(out, v);
            }
            for (ssize_t i = 0; i < plrIds.shape(0); ++i) {
                appendFloat(out, playerStatusValue(p, static_cast<PlayerStatus>(plrIds(i))));
            }

            appendInt(out, bc.monsters.monsterCount);
            for (int i = 0; i < bc.monsters.monsterCount; ++i) {
                const Monster &mon = bc.monsters.arr[i];
                for (int v : {static_cast<int>(mon.id), static_cast<int>(mon.curHp),
                              static_cast<int>(mon.block), static_cast<int>(mon.strength),
                              static_cast<int>(mon.vulnerable), static_cast<int>(mon.weak),
                              static_cast<int>(mon.poison), static_cast<int>(mon.artifact),
                              static_cast<int>(mon.metallicize), static_cast<int>(mon.platedArmor),
                              static_cast<int>(mon.regen), static_cast<int>(mon.moveHistory[0])}) {
                    appendInt(out, v);
                }
                for (ssize_t j = 0; j < monIds.shape(0); ++j) {
                    appendFloat(out, monsterStatusValue(mon, static_cast<MonsterStatus>(monIds(j))));
                }
            }

            // Hand order has no game effect, so the hand keys as a multiset.
            std::vector<std::array<int, 4>> hand;
            hand.reserve(bc.cards.cardsInHand);
            for (int i = 0; i < bc.cards.cardsInHand; ++i) {
                const CardInstance &c = bc.cards.hand[i];
                hand.push_back({static_cast<int>(c.id), c.upgraded ? 1 : 0,
                                static_cast<int>(c.costForTurn), c.retain ? 1 : 0});
            }
            std::sort(hand.begin(), hand.end());
            appendInt(out, static_cast<int>(hand.size()));
            for (const auto &card : hand) {
                for (int v : card) {
                    appendInt(out, v);
                }
            }
            appendPile(out, bc.cards.drawPile.begin(), bc.cards.drawPile.end());
            appendPile(out, bc.cards.discardPile.begin(), bc.cards.discardPile.end());
            appendPile(out, bc.cards.exhaustPile.begin(), bc.cards.exhaustPile.end());

            appendInt(out, bc.potionCapacity);
            for (int i = 0; i < bc.potionCapacity; ++i) {
                appendInt(out, static_cast<int>(bc.potions[i]));
            }

            // Which select is pending (the Python key's _card_select_key).
            if (bc.inputState == InputState::CARD_SELECT) {
                appendInt(out, static_cast<int>(bc.cardSelectInfo.cardSelectTask));
                if (selectHasOfferedCards(bc.cardSelectInfo)) {
                    for (CardId c : bc.cardSelectInfo.cards) {
                        appendInt(out, static_cast<int>(c));
                    }
                }
            }
            return py::bytes(out);
        }, py::arg("player_status_ids"), py::arg("monster_status_ids"),
           "Canonical in-combat transposition key as bytes, built in one call.")

        // State
        .def_readonly("outcome", &BattleContext::outcome)
        .def_readonly("input_state", &BattleContext::inputState)
        .def_readonly("turn", &BattleContext::turn)
        .def_readonly("is_battle_over", &BattleContext::isBattleOver)
        .def_readonly("ascension", &BattleContext::ascension)
        .def_readonly("encounter", &BattleContext::encounter)

        // Player
        .def_readonly("player", &BattleContext::player)

        // Potions in combat
        .def_readonly("potion_count", &BattleContext::potionCount)
        .def_readonly("potion_capacity", &BattleContext::potionCapacity)
        .def_property_readonly("potions", [](const BattleContext &bc) {
            std::vector<Potion> pots(bc.potions.begin(), bc.potions.begin() + bc.potionCapacity);
            return pots;
        })

        // Monsters
        .def_property_readonly("monsters", [](const BattleContext &bc) {
            std::vector<Monster> ms;
            for (int i = 0; i < bc.monsters.monsterCount; i++) {
                ms.push_back(bc.monsters.arr[i]);
            }
            return ms;
        })
        .def_property_readonly("monster_count", [](const BattleContext &bc) {
            return bc.monsters.monsterCount;
        })
        .def_property_readonly("monsters_alive", [](const BattleContext &bc) {
            return bc.monsters.monstersAlive;
        })

        // Cards
        .def("get_pile_token_array",
             [](const BattleContext &bc, int pile_id,
                py::array_t<int64_t> token_table, int max_size) {
            // Returns a numpy int64 array of size `max_size` where out[i] is
            // the network's card-token ID for pile entry i (0 = padding when
            // the pile is shorter than max_size or the card isn't in the
            // whitelist). Eliminates the Python `_encode_card_pile` loop:
            // C++ does one walk and looks up tokens via the pre-built table.
            //
            // pile_id: 0=hand, 1=draw, 2=discard, 3=exhaust
            // token_table: flat int64[NUM_CARD_IDS * 2]; index = card_id*2 + upgraded.
            //              Caller builds it once at module load from CARD_TO_IDX.
            py::array_t<int64_t> out(max_size);
            auto out_buf = out.mutable_unchecked<1>();
            for (int i = 0; i < max_size; i++) out_buf(i) = 0;
            auto tt = token_table.unchecked<1>();
            ssize_t tt_size = tt.shape(0);

            auto fill = [&](auto it, auto end) {
                ssize_t i = 0;
                for (; it != end && i < (ssize_t)max_size; ++it, ++i) {
                    int cid = static_cast<int>(it->id);
                    int idx = cid * 2 + (it->upgraded ? 1 : 0);
                    if (idx >= 0 && idx < tt_size) {
                        out_buf(i) = tt(idx);
                    }
                }
            };

            switch (pile_id) {
                case 0: fill(bc.cards.hand.begin(),
                             bc.cards.hand.begin() + bc.cards.cardsInHand); break;
                case 1: fill(bc.cards.drawPile.begin(), bc.cards.drawPile.end()); break;
                case 2: fill(bc.cards.discardPile.begin(),
                             bc.cards.discardPile.end()); break;
                case 3: fill(bc.cards.exhaustPile.begin(),
                             bc.cards.exhaustPile.end()); break;
                default:
                    throw std::invalid_argument(
                        "pile_id must be 0=hand, 1=draw, 2=discard, 3=exhaust");
            }
            return out;
        }, py::arg("pile_id"), py::arg("token_table"), py::arg("max_size"),
           "Vectorized pile encoding: returns int64[max_size] of network tokens.")

        .def_property_readonly("hand", [](const BattleContext &bc) {
            return std::vector<CardInstance>(bc.cards.hand.begin(), bc.cards.hand.begin() + bc.cards.cardsInHand);
        })
        .def_property_readonly("hand_size", [](const BattleContext &bc) {
            return bc.cards.cardsInHand;
        })
        // Test hook. No normal card play queues an ExhaustSpecificCardInHand
        // whose hand index has gone stale, so tests call this directly to
        // reach the uniqueId fallback search.
        .def("_exhaust_specific_card_in_hand", [](BattleContext &bc, int idx, std::int16_t uniqueId) {
            bc.exhaustSpecificCardInHand(idx, uniqueId);
        }, py::arg("idx"), py::arg("unique_id"),
        "Test hook: run BattleContext::exhaustSpecificCardInHand(idx, unique_id).")
        .def_property_readonly("draw_pile", [](const BattleContext &bc) {
            return std::vector<CardInstance>(bc.cards.drawPile.begin(), bc.cards.drawPile.end());
        })
        .def_property_readonly("discard_pile", [](const BattleContext &bc) {
            return std::vector<CardInstance>(bc.cards.discardPile.begin(), bc.cards.discardPile.end());
        })
        .def_property_readonly("exhaust_pile", [](const BattleContext &bc) {
            return std::vector<CardInstance>(bc.cards.exhaustPile.begin(), bc.cards.exhaustPile.end());
        })

        // Is the battle actually over (outcome decided)?
        .def("is_over", [](const BattleContext &bc) {
            return bc.outcome != Outcome::UNDECIDED;
        }, "check if battle outcome has been decided")

        // Get legal combat actions
        .def("get_legal_actions", [](const BattleContext &bc) -> std::vector<search::Action> {
            if (bc.outcome != Outcome::UNDECIDED) {
                return {};
            }
            if (bc.inputState == InputState::PLAYER_NORMAL) {
                std::vector<search::Action> actions;
                // End turn is always legal
                actions.push_back(search::Action(search::ActionType::END_TURN));

                // Enumerate playable cards
                for (int i = 0; i < bc.cards.cardsInHand; i++) {
                    const auto &card = bc.cards.hand[i];
                    if (card.requiresTarget()) {
                        for (int t = 0; t < bc.monsters.monsterCount; t++) {
                            if (bc.monsters.arr[t].isTargetable()) {
                                search::Action a(search::ActionType::CARD, i, t);
                                if (a.isValidAction(bc)) {
                                    actions.push_back(a);
                                }
                            }
                        }
                    } else {
                        search::Action a(search::ActionType::CARD, i, 0);
                        if (a.isValidAction(bc)) {
                            actions.push_back(a);
                        }
                    }
                }

                // Enumerate potions: single-target potions get one action per
                // targetable enemy; untargeted potions get exactly one action
                // (target 0), regardless of enemy count. Emitting one per enemy
                // for untargeted potions splits search visits across
                // equivalent moves on multi-enemy fights.
                for (int i = 0; i < bc.potionCapacity; i++) {
                    const Potion p = bc.potions[i];
                    if (p == Potion::EMPTY_POTION_SLOT || p == Potion::INVALID) {
                        continue;
                    }
                    if (potionRequiresTarget(p)) {
                        for (int t = 0; t < bc.monsters.monsterCount; t++) {
                            if (bc.monsters.arr[t].isTargetable()) {
                                search::Action a(search::ActionType::POTION, i, t);
                                if (a.isValidAction(bc)) {
                                    actions.push_back(a);
                                }
                            }
                        }
                    } else {
                        search::Action a(search::ActionType::POTION, i, 0);
                        if (a.isValidAction(bc)) {
                            actions.push_back(a);
                        }
                    }
                }

                return actions;
            } else if (bc.inputState == InputState::CARD_SELECT) {
                return search::Action::enumerateCardSelectActions(bc);
            }
            return {};
        }, "enumerate all legal actions in the current battle state")

        .def_readonly("loop_count", &BattleContext::loopCount)

        // Step: execute an action and advance to next decision point
        .def("step", [](BattleContext &bc, const search::Action &action) {
            action.execute(bc);
        }, "execute a combat action")

        .def("__repr__", [](const BattleContext &bc) {
            std::ostringstream oss;
            oss << bc;
            return "<BattleContext " + oss.str() + ">";
        });

    // ============================
    // Extend GameContext with action interface
    // ============================
    // We add these as module-level functions since GameContext is already bound
    m.def("clone_game_context", [](const GameContext &gc) { return GameContext(gc); },
        "Copy-constructor clone, without copy.deepcopy's memo-dict overhead.");

    // Every per-state combat encoding sts_rl/encoder.py's encode_state produces, in
    // one call: what the Python path builds with ~150 pybind crossings and ~15
    // numpy allocations. Same arithmetic as the Python, operation for operation
    // (double where Python divides Python numbers, float32 where it divides a
    // float32 array), so the outputs are bit-identical; the encoder's tests compare
    // the two. The map, shop, event and input squashing stay in Python.
    //
    // Tables are int32/int64 arrays indexed by engine enum value: relic_table and
    // potion_table give the encoder's index (-1 = not encoded), monster_table the
    // MONSTER_TO_IDX index (0 = unknown). Returns a dict keyed by the Encodings
    // value names.
    m.def("encode_combat_obs",
          [](const GameContext &gc, const BattleContext &bc,
             py::array_t<int64_t> card_tokens, py::array_t<int32_t> relic_table,
             py::array_t<int32_t> potion_table, py::array_t<int32_t> monster_table,
             int num_monsters, py::array_t<int32_t> enemy_status_ids,
             py::array_t<bool> enemy_status_boolean, py::array_t<int32_t> player_status_ids,
             int num_relics, int max_deck, int max_hand, int max_enemies, int max_potions,
             bool incoming_damage) {
        const auto tt = card_tokens.unchecked<1>();
        const auto rt = relic_table.unchecked<1>();
        const auto pt = potion_table.unchecked<1>();
        const auto mt = monster_table.unchecked<1>();
        const auto es = enemy_status_ids.unchecked<1>();
        const auto eb = enemy_status_boolean.unchecked<1>();
        const auto ps = player_status_ids.unchecked<1>();
        const ssize_t nEs = es.shape(0), nPs = ps.shape(0);
        const int enemyBase = 21 + static_cast<int>(nEs);           // ENEMY_FEATURES
        const int enemyW = enemyBase + (incoming_damage ? 2 : 0);
        const int playerBase = 10 + static_cast<int>(nPs);          // COMBAT_PLAYER_SIZE
        const int playerW = playerBase + (incoming_damage ? 3 : 0);

        auto zeros_i = [](ssize_t n) {
            py::array_t<int64_t> a(n); std::fill_n(a.mutable_data(), n, 0); return a; };
        auto zeros_f = [](std::vector<ssize_t> shape) {
            py::array_t<float> a(shape); std::fill_n(a.mutable_data(), a.size(), 0.0f); return a; };
        auto tokens = [&](auto it, auto end, ssize_t n) {
            auto a = zeros_i(n); auto *o = a.mutable_data(); ssize_t i = 0;
            for (; it != end && i < n; ++it, ++i) {
                const int idx = static_cast<int>(it->id) * 2 + (it->upgraded ? 1 : 0);
                if (idx >= 0 && idx < tt.shape(0)) o[i] = tt(idx);
            }
            return a;
        };
        const auto &cards = bc.cards;
        const auto &p = bc.player;
        py::dict out;

        out["DECK"] = tokens(gc.deck.cards.begin(), gc.deck.cards.end(), max_deck);
        out["HAND"] = tokens(cards.hand.begin(), cards.hand.begin() + cards.cardsInHand, max_hand);
        out["DRAW_PILE"] = tokens(cards.drawPile.begin(), cards.drawPile.end(), max_deck);
        out["DISCARD_PILE"] = tokens(cards.discardPile.begin(), cards.discardPile.end(), max_deck);
        out["EXHAUST_PILE"] = tokens(cards.exhaustPile.begin(), cards.exhaustPile.end(), max_deck);

        auto relics = zeros_f({num_relics});
        for (const auto &r : gc.relics.relics) {
            const int id = static_cast<int>(r.id);
            if (id >= 0 && id < rt.shape(0) && rt(id) >= 0) relics.mutable_data()[rt(id)] = 1.0f;
        }
        out["RELICS"] = relics;

        auto potions = zeros_i(max_potions);
        for (int i = 0; i < bc.potionCapacity && i < max_potions; ++i) {
            const int id = static_cast<int>(bc.potions[i]);
            potions.mutable_data()[i] = (id >= 0 && id < pt.shape(0) && pt(id) >= 0) ? pt(id) : 0;
        }
        out["POTIONS"] = potions;

        // encode_state: _boss_floor = min(act*17, 56); floors_to_boss =
        // max(0.0, boss - floor) / 17; within = floor % 17; next elite = (6 - within % 6) % 6.
        auto ctx = zeros_f({2});
        const int bossFloor = std::min(gc.act * 17, 56);
        ctx.mutable_data()[0] = static_cast<float>(std::max(0.0, static_cast<double>(bossFloor - gc.floorNum)) / 17.0);
        const int within = ((gc.floorNum % 17) + 17) % 17;
        const int nextElite = ((6 - within % 6) % 6 + 6) % 6;
        ctx.mutable_data()[1] = static_cast<float>(std::min(static_cast<double>(nextElite), 6.0) / 6.0);
        out["COMBAT_CONTEXT"] = ctx;

        auto scalars = zeros_f({8});
        {
            float *s = scalars.mutable_data();
            s[0] = static_cast<float>(static_cast<double>(p.curHp) / std::max(p.maxHp, 1));
            s[1] = static_cast<float>(p.maxHp / 100.0);
            s[2] = static_cast<float>(gc.gold / 1000.0);
            s[3] = static_cast<float>(gc.floorNum / 60.0);
            s[4] = static_cast<float>(gc.act / 4.0);
            s[5] = static_cast<float>(p.energy / 10.0);
            s[6] = static_cast<float>(p.block / 100.0);
            s[7] = 1.0f;
        }
        out["SCALARS"] = scalars;

        auto enemies = zeros_f({max_enemies, enemyW});
        auto ids = zeros_i(max_enemies), mv = zeros_i(max_enemies), pmv = zeros_i(max_enemies);
        int total = 0;
        for (int i = 0; i < bc.monsters.monsterCount && i < max_enemies; ++i) {
            const Monster &m = bc.monsters.arr[i];
            float *row = enemies.mutable_data() + static_cast<ssize_t>(i) * enemyW;
            const int mid = (static_cast<int>(m.id) >= 0 && static_cast<int>(m.id) < mt.shape(0))
                            ? mt(static_cast<int>(m.id)) : 0;
            const auto dmg = m.getMoveBaseDamage(bc);
            row[0] = static_cast<float>(static_cast<double>(mid) / num_monsters);
            row[1] = static_cast<float>(static_cast<double>(m.curHp) / std::max(m.maxHp, 1));
            row[2] = static_cast<float>(m.maxHp / 200.0);
            row[3] = static_cast<float>(m.block / 100.0);
            row[4] = static_cast<float>(m.strength / 20.0);
            row[5] = static_cast<float>(m.vulnerable / 5.0);
            row[6] = static_cast<float>(m.weak / 5.0);
            row[7] = static_cast<float>(m.poison / 20.0);
            row[8] = m.isAlive() ? 1.0f : 0.0f;
            row[9] = m.isAttacking() ? 1.0f : 0.0f;
            row[10] = static_cast<float>(dmg.damage / 100.0);
            row[11] = static_cast<float>(static_cast<int>(dmg.attackCount) / 5.0);
            row[12] = m.isEscaping() ? 1.0f : 0.0f;
            row[13] = static_cast<float>(m.metallicize / 20.0);
            row[14] = static_cast<float>(m.platedArmor / 20.0);
            row[15] = static_cast<float>(m.artifact / 5.0);
            row[16] = static_cast<float>(m.regen / 10.0);
            row[17] = static_cast<float>(bc.turn / 20.0);
            row[18] = m.isBlocking() ? 1.0f : 0.0f;
            row[19] = m.isBuffing() ? 1.0f : 0.0f;
            row[20] = m.isDebuffing() ? 1.0f : 0.0f;
            for (ssize_t j = 0; j < nEs; ++j) {
                const float raw = monsterStatusValue(m, static_cast<MonsterStatus>(es(j)));
                row[21 + j] = eb(j) ? (raw > 0.0f ? 1.0f : 0.0f) : raw / 20.0f;   // float32, as numpy
            }
            if (m.isAlive()) {
                ids.mutable_data()[i] = mid + 1;
                mv.mutable_data()[i] = static_cast<int>(m.moveHistory[0]);
                pmv.mutable_data()[i] = static_cast<int>(m.moveHistory[1]);
                if (incoming_damage) {
                    const int perHit = dmg.damage > 0 ? m.calculateDamageToPlayer(bc, dmg.damage) : 0;
                    const int hits = dmg.damage > 0 ? static_cast<int>(dmg.attackCount) : 0;
                    row[enemyBase] = static_cast<float>(perHit / 100.0);
                    row[enemyBase + 1] = static_cast<float>(perHit * hits / 100.0);
                    total += perHit * hits;
                }
            }
        }
        out["ENEMIES"] = enemies;
        out["ENEMY_IDS"] = ids;
        out["MONSTER_MOVE_ID"] = mv;
        out["MONSTER_PREV_MOVE_ID"] = pmv;

        auto player = zeros_f({playerW});
        {
            float *o = player.mutable_data();
            auto status = [&](PlayerStatus s) { return playerStatusValue(p, s); };
            o[0] = static_cast<float>(p.energy / 10.0);
            o[1] = static_cast<float>(p.block / 100.0);
            o[2] = static_cast<float>(p.strength / 20.0);
            o[3] = static_cast<float>(p.dexterity / 20.0);
            o[4] = static_cast<float>(static_cast<int>(status(PlayerStatus::VULNERABLE)) / 5.0);
            o[5] = static_cast<float>(static_cast<int>(status(PlayerStatus::WEAK)) / 5.0);
            o[6] = static_cast<float>(static_cast<int>(status(PlayerStatus::FRAIL)) / 5.0);
            o[7] = static_cast<float>(p.cardsPlayedThisTurn / 10.0);
            o[8] = static_cast<float>(p.attacksPlayedThisTurn / 10.0);
            o[9] = static_cast<float>(static_cast<double>(cards.cardsInHand) / max_hand);
            for (ssize_t j = 0; j < nPs; ++j) {
                o[10 + j] = playerStatusValue(p, static_cast<PlayerStatus>(ps(j))) / 20.0f;
            }
            if (incoming_damage) {
                const int afterBlock = std::max(0, total - p.block);
                o[playerBase] = static_cast<float>(total / 100.0);
                o[playerBase + 1] = static_cast<float>(afterBlock / 100.0);
                o[playerBase + 2] = static_cast<float>(static_cast<double>(afterBlock) / std::max(p.curHp, 1));
            }
        }
        out["PLAYER"] = player;

        auto costs = zeros_f({max_hand});
        for (int i = 0; i < cards.cardsInHand && i < max_hand; ++i) {
            costs.mutable_data()[i] = static_cast<float>(std::max(0, static_cast<int>(cards.hand[i].costForTurn)) / 5.0);
        }
        out["HAND_COSTS"] = costs;
        return out;
    }, py::arg("gc"), py::arg("bc"), py::arg("card_tokens"), py::arg("relic_table"),
       py::arg("potion_table"), py::arg("monster_table"), py::arg("num_monsters"),
       py::arg("enemy_status_ids"), py::arg("enemy_status_boolean"), py::arg("player_status_ids"),
       py::arg("num_relics"), py::arg("max_deck"), py::arg("max_hand"), py::arg("max_enemies"),
       py::arg("max_potions"), py::arg("incoming_damage"),
       "All per-state combat encodings of sts_rl.encoder.encode_state, bit-identical.");

    // encode_combat_obs, written into two caller-owned buffers instead of 15 new
    // arrays, so the caller can squash and hand the network every float input with
    // one call each. Same arithmetic as encode_combat_obs (bit-identical).
    //   floats (float32): RELICS[num_relics] COMBAT_CONTEXT[2] SCALARS[8]
    //                     ENEMIES[max_enemies x enemy_w] PLAYER[player_w] HAND_COSTS[max_hand]
    //   ints   (int64):   DECK[max_deck] HAND[max_hand] DRAW_PILE[max_deck]
    //                     DISCARD_PILE[max_deck] EXHAUST_PILE[max_deck] POTIONS[max_potions]
    //                     ENEMY_IDS MONSTER_MOVE_ID MONSTER_PREV_MOVE_ID [max_enemies each]
    // enemy_w = 21 + len(enemy_status_ids) (+2 with incoming_damage), player_w =
    // 10 + len(player_status_ids) (+3). The buffers may be longer (the caller keeps
    // the map, shop and event after these); only these regions are written.
    m.def("encode_combat_obs_into",
          [](const GameContext &gc, const BattleContext &bc,
             py::array_t<float, py::array::c_style> fbuf, py::array_t<int64_t, py::array::c_style> ibuf,
             py::array_t<int64_t> card_tokens, py::array_t<int32_t> relic_table,
             py::array_t<int32_t> potion_table, py::array_t<int32_t> monster_table,
             int num_monsters, py::array_t<int32_t> enemy_status_ids,
             py::array_t<bool> enemy_status_boolean, py::array_t<int32_t> player_status_ids,
             int num_relics, int max_deck, int max_hand, int max_enemies, int max_potions,
             bool incoming_damage) {
        const auto tt = card_tokens.unchecked<1>();
        const auto rt = relic_table.unchecked<1>();
        const auto pt = potion_table.unchecked<1>();
        const auto mt = monster_table.unchecked<1>();
        const auto es = enemy_status_ids.unchecked<1>();
        const auto eb = enemy_status_boolean.unchecked<1>();
        const auto ps = player_status_ids.unchecked<1>();
        const ssize_t nEs = es.shape(0), nPs = ps.shape(0);
        const int enemyBase = 21 + static_cast<int>(nEs);
        const int enemyW = enemyBase + (incoming_damage ? 2 : 0);
        const int playerBase = 10 + static_cast<int>(nPs);
        const int playerW = playerBase + (incoming_damage ? 3 : 0);
        const ssize_t nF = num_relics + 2 + 8 + static_cast<ssize_t>(max_enemies) * enemyW + playerW + max_hand;
        const ssize_t nI = 4 * static_cast<ssize_t>(max_deck) + max_hand + max_potions + 3 * max_enemies;
        if (fbuf.size() < nF || ibuf.size() < nI) {
            throw std::invalid_argument("encode_combat_obs_into: buffers too small");
        }
        float *f = fbuf.mutable_data();
        int64_t *in = ibuf.mutable_data();
        std::fill_n(f, nF, 0.0f);
        std::fill_n(in, nI, 0);

        float *relics = f, *ctx = relics + num_relics, *scalars = ctx + 2, *enemies = scalars + 8;
        float *player = enemies + static_cast<ssize_t>(max_enemies) * enemyW, *costs = player + playerW;
        int64_t *deck = in, *hand = deck + max_deck, *draw = hand + max_hand, *discard = draw + max_deck;
        int64_t *exhaust = discard + max_deck, *potions = exhaust + max_deck, *ids = potions + max_potions;
        int64_t *mv = ids + max_enemies, *pmv = mv + max_enemies;

        auto tokens = [&](auto it, auto end, int64_t *o, ssize_t n) {
            for (ssize_t i = 0; it != end && i < n; ++it, ++i) {
                const int idx = static_cast<int>(it->id) * 2 + (it->upgraded ? 1 : 0);
                if (idx >= 0 && idx < tt.shape(0)) o[i] = tt(idx);
            }
        };
        const auto &cards = bc.cards;
        const auto &p = bc.player;
        tokens(gc.deck.cards.begin(), gc.deck.cards.end(), deck, max_deck);
        tokens(cards.hand.begin(), cards.hand.begin() + cards.cardsInHand, hand, max_hand);
        tokens(cards.drawPile.begin(), cards.drawPile.end(), draw, max_deck);
        tokens(cards.discardPile.begin(), cards.discardPile.end(), discard, max_deck);
        tokens(cards.exhaustPile.begin(), cards.exhaustPile.end(), exhaust, max_deck);

        for (const auto &r : gc.relics.relics) {
            const int id = static_cast<int>(r.id);
            if (id >= 0 && id < rt.shape(0) && rt(id) >= 0) relics[rt(id)] = 1.0f;
        }
        for (int i = 0; i < bc.potionCapacity && i < max_potions; ++i) {
            const int id = static_cast<int>(bc.potions[i]);
            potions[i] = (id >= 0 && id < pt.shape(0) && pt(id) >= 0) ? pt(id) : 0;
        }

        const int bossFloor = std::min(gc.act * 17, 56);
        ctx[0] = static_cast<float>(std::max(0.0, static_cast<double>(bossFloor - gc.floorNum)) / 17.0);
        const int within = ((gc.floorNum % 17) + 17) % 17;
        const int nextElite = ((6 - within % 6) % 6 + 6) % 6;
        ctx[1] = static_cast<float>(std::min(static_cast<double>(nextElite), 6.0) / 6.0);

        scalars[0] = static_cast<float>(static_cast<double>(p.curHp) / std::max(p.maxHp, 1));
        scalars[1] = static_cast<float>(p.maxHp / 100.0);
        scalars[2] = static_cast<float>(gc.gold / 1000.0);
        scalars[3] = static_cast<float>(gc.floorNum / 60.0);
        scalars[4] = static_cast<float>(gc.act / 4.0);
        scalars[5] = static_cast<float>(p.energy / 10.0);
        scalars[6] = static_cast<float>(p.block / 100.0);
        scalars[7] = 1.0f;

        int total = 0;
        for (int i = 0; i < bc.monsters.monsterCount && i < max_enemies; ++i) {
            const Monster &m = bc.monsters.arr[i];
            float *row = enemies + static_cast<ssize_t>(i) * enemyW;
            const int mid = (static_cast<int>(m.id) >= 0 && static_cast<int>(m.id) < mt.shape(0))
                            ? mt(static_cast<int>(m.id)) : 0;
            const auto dmg = m.getMoveBaseDamage(bc);
            row[0] = static_cast<float>(static_cast<double>(mid) / num_monsters);
            row[1] = static_cast<float>(static_cast<double>(m.curHp) / std::max(m.maxHp, 1));
            row[2] = static_cast<float>(m.maxHp / 200.0);
            row[3] = static_cast<float>(m.block / 100.0);
            row[4] = static_cast<float>(m.strength / 20.0);
            row[5] = static_cast<float>(m.vulnerable / 5.0);
            row[6] = static_cast<float>(m.weak / 5.0);
            row[7] = static_cast<float>(m.poison / 20.0);
            row[8] = m.isAlive() ? 1.0f : 0.0f;
            row[9] = m.isAttacking() ? 1.0f : 0.0f;
            row[10] = static_cast<float>(dmg.damage / 100.0);
            row[11] = static_cast<float>(static_cast<int>(dmg.attackCount) / 5.0);
            row[12] = m.isEscaping() ? 1.0f : 0.0f;
            row[13] = static_cast<float>(m.metallicize / 20.0);
            row[14] = static_cast<float>(m.platedArmor / 20.0);
            row[15] = static_cast<float>(m.artifact / 5.0);
            row[16] = static_cast<float>(m.regen / 10.0);
            row[17] = static_cast<float>(bc.turn / 20.0);
            row[18] = m.isBlocking() ? 1.0f : 0.0f;
            row[19] = m.isBuffing() ? 1.0f : 0.0f;
            row[20] = m.isDebuffing() ? 1.0f : 0.0f;
            for (ssize_t j = 0; j < nEs; ++j) {
                const float raw = monsterStatusValue(m, static_cast<MonsterStatus>(es(j)));
                row[21 + j] = eb(j) ? (raw > 0.0f ? 1.0f : 0.0f) : raw / 20.0f;
            }
            if (m.isAlive()) {
                ids[i] = mid + 1;
                mv[i] = static_cast<int>(m.moveHistory[0]);
                pmv[i] = static_cast<int>(m.moveHistory[1]);
                if (incoming_damage) {
                    const int perHit = dmg.damage > 0 ? m.calculateDamageToPlayer(bc, dmg.damage) : 0;
                    const int hits = dmg.damage > 0 ? static_cast<int>(dmg.attackCount) : 0;
                    row[enemyBase] = static_cast<float>(perHit / 100.0);
                    row[enemyBase + 1] = static_cast<float>(perHit * hits / 100.0);
                    total += perHit * hits;
                }
            }
        }

        player[0] = static_cast<float>(p.energy / 10.0);
        player[1] = static_cast<float>(p.block / 100.0);
        player[2] = static_cast<float>(p.strength / 20.0);
        player[3] = static_cast<float>(p.dexterity / 20.0);
        player[4] = static_cast<float>(static_cast<int>(playerStatusValue(p, PlayerStatus::VULNERABLE)) / 5.0);
        player[5] = static_cast<float>(static_cast<int>(playerStatusValue(p, PlayerStatus::WEAK)) / 5.0);
        player[6] = static_cast<float>(static_cast<int>(playerStatusValue(p, PlayerStatus::FRAIL)) / 5.0);
        player[7] = static_cast<float>(p.cardsPlayedThisTurn / 10.0);
        player[8] = static_cast<float>(p.attacksPlayedThisTurn / 10.0);
        player[9] = static_cast<float>(static_cast<double>(cards.cardsInHand) / max_hand);
        for (ssize_t j = 0; j < nPs; ++j) {
            player[10 + j] = playerStatusValue(p, static_cast<PlayerStatus>(ps(j))) / 20.0f;
        }
        if (incoming_damage) {
            const int afterBlock = std::max(0, total - p.block);
            player[playerBase] = static_cast<float>(total / 100.0);
            player[playerBase + 1] = static_cast<float>(afterBlock / 100.0);
            player[playerBase + 2] = static_cast<float>(static_cast<double>(afterBlock) / std::max(p.curHp, 1));
        }

        for (int i = 0; i < cards.cardsInHand && i < max_hand; ++i) {
            costs[i] = static_cast<float>(std::max(0, static_cast<int>(cards.hand[i].costForTurn)) / 5.0);
        }
    }, py::arg("gc"), py::arg("bc"), py::arg("fbuf"), py::arg("ibuf"), py::arg("card_tokens"),
       py::arg("relic_table"), py::arg("potion_table"), py::arg("monster_table"),
       py::arg("num_monsters"), py::arg("enemy_status_ids"), py::arg("enemy_status_boolean"),
       py::arg("player_status_ids"), py::arg("num_relics"), py::arg("max_deck"), py::arg("max_hand"),
       py::arg("max_enemies"), py::arg("max_potions"), py::arg("incoming_damage"),
       "encode_combat_obs into caller-owned float32 / int64 buffers (layout in the source).");

    // sts_rl.encoder.encode_actions for in-combat actions: (max_actions, 6) int64 rows
    // [category, card/potion token, source, target + 1, 0, cost]; categories 0 card,
    // 1 potion, 2 end turn, 3 card select. Rows past len(actions) are zero.
    m.def("encode_combat_actions",
          [](const BattleContext &bc, const std::vector<search::Action> &actions,
             py::array_t<int64_t> card_tokens, py::array_t<int32_t> potion_table, int max_actions) {
        const auto tt = card_tokens.unchecked<1>();
        const auto pt = potion_table.unchecked<1>();
        py::array_t<int64_t> out({static_cast<ssize_t>(max_actions), static_cast<ssize_t>(6)});
        int64_t *o = out.mutable_data();
        std::fill_n(o, static_cast<ssize_t>(max_actions) * 6, 0);
        const int handSize = bc.cards.cardsInHand;
        const int n = std::min(static_cast<int>(actions.size()), max_actions);
        for (int i = 0; i < n; ++i) {
            const auto &a = actions[i];
            int64_t *row = o + static_cast<ssize_t>(i) * 6;
            const int src = a.getSourceIdx(), tgt = a.getTargetIdx();
            switch (a.getActionType()) {
                case search::ActionType::CARD: {
                    int64_t tok = 0, cost = 0;
                    if (src < handSize) {
                        const auto &c = bc.cards.hand[src];
                        const int idx = static_cast<int>(c.id) * 2 + (c.upgraded ? 1 : 0);
                        if (idx >= 0 && idx < tt.shape(0)) tok = tt(idx);
                        cost = std::max(0, std::min(7, static_cast<int>(c.costForTurn)));
                    }
                    row[0] = 0; row[1] = tok; row[2] = src; row[3] = tgt + 1; row[5] = cost;
                    break;
                }
                case search::ActionType::POTION: {
                    int64_t tok = 0;
                    if (src < bc.potionCapacity) {
                        const int id = static_cast<int>(bc.potions[src]);
                        tok = (id >= 0 && id < pt.shape(0) && pt(id) >= 0) ? pt(id) : 0;
                    }
                    row[0] = 1; row[1] = tok; row[2] = src; row[3] = tgt + 1;
                    break;
                }
                case search::ActionType::END_TURN:
                    row[0] = 2;
                    break;
                case search::ActionType::SINGLE_CARD_SELECT:
                case search::ActionType::MULTI_CARD_SELECT:
                    row[0] = 3; row[2] = std::min(src, max_actions - 1);
                    break;
            }
        }
        return out;
    }, py::arg("bc"), py::arg("actions"), py::arg("card_tokens"), py::arg("potion_table"),
       py::arg("max_actions"), "sts_rl.encoder.encode_actions for in-combat actions.");

    // Master-deck counterpart of BattleContext.get_pile_token_array: same
    // token_table layout (index = card_id*2 + upgraded) and zero padding.
    m.def("get_deck_token_array",
          [](const GameContext &gc, py::array_t<int64_t> token_table, int max_size) {
        py::array_t<int64_t> out(max_size);
        auto out_buf = out.mutable_unchecked<1>();
        auto tt = token_table.unchecked<1>();
        for (int i = 0; i < max_size; ++i) {
            out_buf(i) = 0;
        }
        int i = 0;
        for (const auto &card : gc.deck.cards) {
            if (i >= max_size) {
                break;
            }
            const int idx = static_cast<int>(card.id) * 2 + (card.upgraded ? 1 : 0);
            if (idx >= 0 && idx < tt.shape(0)) {
                out_buf(i) = tt(idx);
            }
            ++i;
        }
        return out;
    }, py::arg("gc"), py::arg("token_table"), py::arg("max_size"),
       "Master deck as int64[max_size] network tokens in one call.");

    m.def("get_legal_game_actions", [](const GameContext &gc) {
        return search::GameAction::getAllActionsInState(gc);
    }, "get all legal non-combat actions for the current game state");

    // Jump a run to the start of `act` with its current deck/relics/HP/potions:
    // act-entry heal, fresh map, that act's monster/elite/boss lists and event
    // pools, screen = MAP_SCREEN (same as the natural boss-chest transition).
    // Used by mini-climb rollouts (act 4) and the act-3 climb tooling. Keys are
    // left as they are; callers starting before act 4 seed them. The map is
    // detached from any GameContext copies first, because copies share the
    // map shared_ptr and transitionToAct overwrites it in place.
    m.def("transition_to_act", [](GameContext &gc, int act) {
        if (act < 2 || act > 4) {
            throw py::value_error("transition_to_act: act must be 2, 3 or 4");
        }
        if (gc.map) {
            gc.map = std::make_shared<Map>(*gc.map);
        } else {
            gc.map = std::make_shared<Map>();
        }
        gc.regainControlAction = nullptr;
        gc.transitionToAct(act);
    }, py::arg("gc"), py::arg("act"),
    "Start the run at the top of act 2/3/4 with the current deck and relics "
    "(act-entry heal, new map, act encounter lists). Leaves screen_state == MAP_SCREEN.");

    // Honest overworld search: the GameContext counterparts of
    // bc.reseed_combat_rng / bc.resample_hidden_draw_order. Call them on a
    // search copy, never on the state the chosen move is played on.
    m.def("reseed_game_rng", [](GameContext &gc, std::uint64_t seed) {
        gc.reseedHiddenRngs(seed);
    }, py::arg("gc"), py::arg("seed"),
    "Replace every GameContext RNG state (card, event, relic, potion, treasure, "
    "merchant, monster, ...) with one derived from `seed`, and salt the RNGs "
    "built from seed+floor at room entry and combat start. gc.seed is unchanged, "
    "so the current map stays the real one. Doesn't reorder anything already "
    "generated; see resample_hidden_game_info.");
    m.def("resample_hidden_game_info", [](GameContext &gc, std::uint64_t seed) {
        gc.resampleHiddenInfo(seed);
    }, py::arg("gc"), py::arg("seed"),
    "Resample what's already generated but hidden: relic pool order, upcoming "
    "hallway and elite encounters, the A20 second boss, an unopened chest's gold "
    "and relic tier, and Dead Adventurer's remaining loot order. Leaves what the "
    "player can see (map, boss, offered rewards, shop stock) alone.");

    m.def("get_shop", [](const GameContext &gc) -> const Shop& {
        return gc.info.shop;
    }, py::return_value_policy::reference_internal,
    "get the current shop (only valid when screen_state == SHOP_ROOM)");

    m.def("execute_game_action", [](GameContext &gc, const search::GameAction &action) {
        action.execute(gc);
    }, "execute a non-combat action on the game context");

    m.def("create_battle_context", [](const GameContext &gc) {
        BattleContext bc;
        bc.init(gc);
        return bc;
    }, "create a BattleContext from a GameContext in BATTLE screen state");

    m.def("create_battle_context_with_encounter", [](const GameContext &gc, MonsterEncounter encounter) {
        BattleContext bc;
        bc.init(gc, encounter);
        return bc;
    }, py::arg("gc"), py::arg("encounter"),
    "create a BattleContext from a GameContext with a specific encounter");

    m.def("exit_battle", [](const BattleContext &bc, GameContext &gc) {
        bc.exitBattle(gc);
    }, "transfer battle results back to the game context");

    // ============================
    // State-setting helpers for imitation learning
    // ============================

    // Deck manipulation
    m.def("clear_deck", [](GameContext &gc) {
        gc.deck.cards.clear();
        gc.deck.cardTypeCounts = {0, 0, 0, 0};
        gc.deck.upgradeableCount = 0;
        gc.deck.transformableCount = 0;
        gc.deck.bottleIdxs = {-1, -1, -1};
    }, "remove all cards from the deck");

    // Relic manipulation
    m.def("obtain_relic", [](GameContext &gc, RelicId r) {
        return gc.obtainRelic(r);
    }, "add a relic to the game context (triggers relic-on-obtain effects)");

    m.def("clear_relics", [](GameContext &gc) {
        gc.relics.relics.clear();
        gc.relics.relicBits0 = 0;
        gc.relics.relicBits1 = 0;
        gc.relics.relicBits2 = 0;
    }, "remove all relics");

    m.def("add_relic_raw", [](GameContext &gc, RelicId r, int data) {
        gc.relics.add(RelicInstance{r, data});
    }, py::arg("gc"), py::arg("relic_id"), py::arg("data") = 0,
    "add a relic without triggering on-obtain effects (for state reconstruction)");

    // Potion manipulation
    m.def("obtain_potion", [](GameContext &gc, Potion p) {
        gc.obtainPotion(p);
    }, "add a potion to the first empty slot");

    m.def("set_potions", [](GameContext &gc, const std::vector<Potion> &pots) {
        int count = 0;
        for (int i = 0; i < gc.potionCapacity && i < (int)pots.size(); ++i) {
            gc.potions[i] = pots[i];
            if (pots[i] != Potion::EMPTY_POTION_SLOT) ++count;
        }
        for (int i = (int)pots.size(); i < gc.potionCapacity; ++i) {
            gc.potions[i] = Potion::EMPTY_POTION_SLOT;
        }
        gc.potionCount = count;
    }, "set all potion slots directly (for state reconstruction)");
}
