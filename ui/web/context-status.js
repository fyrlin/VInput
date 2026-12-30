// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// A current selection is independent of the last accepted controller report.
const ContextStatus = (() => {
    "use strict";
    const reasons = {
        no_facts: "No recent game information.",
        incomplete: "Some information needed to choose controls is missing.",
        not_in_control: "The player does not have control.",
        dead: "Waiting for the player to respawn.",
        changing_seat: "The player is getting in or out of a vehicle.",
        settling: "Waiting for the new mode to settle."
    };
    const contexts = {
        menu:"Menu", gameplay:"On foot", vehicle:"Car", map:"Map", motorcycle:"Motorcycle",
        boat:"Boat", helicopter:"Helicopter", plane:"Plane", bicycle:"Bicycle", passenger:"Passenger",
        parachute:"Parachute", phone:"Phone"
    };
    function name(e) {
        if (e.context === null) return "No context";
        if (e.context === "minigame") {
            if (e.minigame === "hotwire") return "Hotwire";
            if (e.minigame === "lockpicking") return "Lockpicking";
            return "Minigame";
        }
        return contexts[e.context] || "Waiting for input";
    }
    function describe(e) {
        const manual = e.context_from === "player";
        const source = e.context_from === "simulated" ? "Simulated" : e.context_from === "game" ? "Game data" : "";
        const locked = e.by_hand === false;  // F1 to F5 do nothing before F6
        const reason = (reasons[e.no_context] || "") + (locked && ["no_facts", "incomplete"].includes(e.no_context) ? " Press F6 to choose the mode yourself." : "");
        // The stream reports that gaps were filled, never which specific fields were missing.
        let assumption = "";
        if (e.context_assumed) {
            assumption = "This mode is a guess. " + (e.context === "vehicle" ?
                "Check the vehicle and seat before accelerating." :
                e.context === "menu" ? "Check for a menu, map or cutscene." :
                e.context === "gameplay" ? (locked ? "If a menu is open, press F6, then F1." : "Press F1 if a menu is open.") :
                "Check the selected controls before pressing a key.");
        }
        return {manual, source, reason, assumption};
    }
    return {name, describe};
})();
