#include "../../nfc_magic_app_i.h"
#include "../../magic/protocols/iso15693/iso15693_poller.h"

// The clone, the wipe and the Write UID of an NfcV card, iso15693_mode says which.

// Our iso15693 poller has a simpler event callback than the SDK-style pollers of the other cards. Map its
// outcome onto the shared write events.
static void
    nfc_magic_scene_iso15693_write_poller_callback(Iso15693PollerEvent event, void* context) {
    NfcMagicApp* instance = context;

    // Before every event, terminal or not: the result screens read this copy, a lost card's included,
    // since it may already have had its UID or its gen1 registers written.
    iso15693_poller_get_result(instance->iso15693_poller, &instance->iso15693_result);

    // No default, so -Wswitch makes an event added without a mapping a build error.
    uint32_t custom_event = NfcMagicCustomEventWorkerFail;
    switch(event) {
    case Iso15693PollerEventCardDetected:
        // First activation: the screen goes from the request for the card to "Writing" (mirrors the
        // other magic pollers, which all emit a card-detected event).
        custom_event = NfcMagicCustomEventCardDetected;
        break;
    case Iso15693PollerEventWriteProgress:
        // Same live counter the USCUID-UL clone has: the scene's tick draws it.
        instance->write_progress_current = instance->iso15693_result.blocks_done;
        instance->write_progress_total = instance->iso15693_result.blocks_total;
        return;
    case Iso15693PollerEventSuccess:
        custom_event = NfcMagicCustomEventWorkerSuccess;
        break;
    case Iso15693PollerEventPartial:
        custom_event = NfcMagicCustomEventWorkerPartial;
        break;
    case Iso15693PollerEventCardLost:
        custom_event = NfcMagicCustomEventCardLost;
        break;
    case Iso15693PollerEventNotGen2:
        // gen2 left the UID unchanged (not a gen2 magic card). Offer the opt-in gen1 retry.
        custom_event = NfcMagicCustomEventIso15693NotGen2;
        break;
    case Iso15693PollerEventFail:
        custom_event = NfcMagicCustomEventWorkerFail;
        break;
    }
    view_dispatcher_send_custom_event(instance->view_dispatcher, custom_event);
}

// Every ISO15693 outcome but a plain Success ends on the same result screen, told which one it is
// through its scene state.
static void nfc_magic_scene_iso15693_write_show_result(
    NfcMagicApp* instance,
    NfcMagicIso15693WriteFailReason reason) {
    scene_manager_set_scene_state(instance->scene_manager, NfcMagicSceneIso15693WriteFail, reason);
    scene_manager_next_scene(instance->scene_manager, NfcMagicSceneIso15693WriteFail);
}

static void nfc_magic_scene_iso15693_write_show_progress(NfcMagicApp* instance) {
    switch(instance->iso15693_mode) {
    case NfcMagicIso15693ModeWriteUid:
        nfc_magic_app_show_progress(instance, "Writing the UID", NULL, false);
        break;
    case NfcMagicIso15693ModeWipe:
        nfc_magic_app_show_progress(
            instance, "Wiping", nfc_magic_app_get_card_name(instance), false);
        break;
    case NfcMagicIso15693ModeClone:
        nfc_magic_app_show_progress(
            instance, "Writing", furi_string_get_cstr(instance->file_name), false);
        break;
    }
}

static void nfc_magic_scene_iso15693_write_show_success(NfcMagicApp* instance) {
    const Iso15693PollerResult* result = &instance->iso15693_result;
    const bool is_write_uid = (instance->iso15693_mode == NfcMagicIso15693ModeWriteUid);
    if(is_write_uid) {
        // The poller verified the new UID reads back, so refresh the stored read result too --
        // otherwise re-entering Write UID without a fresh Info read would seed the byte editor
        // from the pre-write UID and look as though the write hadn't taken.
        memcpy(instance->iso15693_data->uid, instance->iso15693_target_uid, ISO15693_3_UID_SIZE);
    }

    // Three ISO15693 successes carry information the plain success screen has nowhere to
    // put: a clone whose file was larger than the card (empty over-capacity, no data lost),
    // a clone that ends with a note -- the survey's three findings, or a gen1 card whose
    // four register addresses the file reached with nothing there, all listed at
    // NfcMagicIso15693WriteFailReasonCloneComplete -- and any wipe, whose sweep length is
    // measured, so a run that stopped short of the card's claim and one that covered it
    // would otherwise look the same. All three go to the result screen. The notes' test
    // below has five terms for four findings, because the card's reported block count and
    // IC reference are recorded separately. It has no mode term: a wipe never sets these
    // fields.
    const bool clone_notes = result->residue_found || result->holds_more ||
                             result->memory_differs || result->ic_ref_differs ||
                             (result->used_gen1 && result->gen1_blocks_skipped);
    if(instance->iso15693_mode == NfcMagicIso15693ModeWipe) {
        nfc_magic_scene_iso15693_write_show_result(
            instance, NfcMagicIso15693WriteFailReasonWipeComplete);
    } else if(clone_notes) {
        nfc_magic_scene_iso15693_write_show_result(
            instance, NfcMagicIso15693WriteFailReasonCloneComplete);
    } else if(result->over_capacity > 0) {
        nfc_magic_scene_iso15693_write_show_result(
            instance, NfcMagicIso15693WriteFailReasonOverCapacity);
    } else {
        nfc_magic_app_show_success(
            instance, is_write_uid ? NfcMagicSuccessWriteUid : NfcMagicSuccessWrite);
    }
}

static void nfc_magic_scene_iso15693_write_show_partial(NfcMagicApp* instance) {
    const Iso15693PollerResult* result = &instance->iso15693_result;
    // A wipe whose blocks cleared but whose UID moved gets its own screen, ahead of the
    // ordinary partial: the block counts are beside the point next to the card's identity
    // changing under an operation that never sends a UID command.
    // Order is a priority: a moved UID outranks a cut sweep, which outranks ordinary
    // block failures. All three are Partial to the poller; they differ in what the user
    // most needs told.
    // The order is also what decides Retry, which is worth saying here because the
    // predicate that grants it cannot: a wipe that was BOTH cut and moved the UID takes the
    // UID branch, and WipeUidChanged is deliberately not retryable -- on gen1 a re-run is
    // another pass over 56/57, the very blocks that moved it. The truncation note still
    // reaches Details there, so the cut is stated; only the button is withheld.
    NfcMagicIso15693WriteFailReason reason;
    if(result->uid_changed) {
        reason = NfcMagicIso15693WriteFailReasonWipeUidChanged;
    } else if(result->pass_truncated && instance->iso15693_mode == NfcMagicIso15693ModeWipe) {
        // Mode-gated because a clone's data pass sets pass_truncated too, and
        // WipeStopped's screen is wipe-specific down to its wording. A cut clone stays on
        // the ordinary partial screen and is qualified there.
        reason = NfcMagicIso15693WriteFailReasonWipeStopped;
    } else {
        reason = NfcMagicIso15693WriteFailReasonPartial;
    }
    nfc_magic_scene_iso15693_write_show_result(instance, reason);
}

static void nfc_magic_scene_iso15693_write_show_fail(NfcMagicApp* instance) {
    const Iso15693PollerResult* result = &instance->iso15693_result;
    // Pick the reason: a Write UID with nothing to prove, a UID that moved somewhere
    // unasked-for, a spent gen1 attempt, a wipe that cleared nothing, an empty-source
    // clone (blocks_total == 0), or a clone whose UID took but whose every data block was
    // rejected. Order matters throughout -- an empty source would satisfy the all-rejected
    // test trivially, and the three UID/gen1 outcomes cut across every mode.
    //
    // NotMagic is only the defensive fallback. A card that simply isn't magic leaves the
    // UID unchanged, which is NotGen2 rather than Fail -- it reaches the gen1 opt-in
    // screen, and declining there returns to the menu. So nothing routed here is known to
    // be an ordinary tag.
    NfcMagicIso15693WriteFailReason reason;
    if(result->uid_unverifiable) {
        // Write UID asked for the UID the card already has, so nothing was sent.
        reason = NfcMagicIso15693WriteFailReasonUidUnverifiable;
    } else if(result->uid_unexpected) {
        // The UID moved, just not to what was asked for. Ahead of every mode-specific
        // reason below, because it is the one Fail that proves the card IS magic and
        // "Not a magic card" would be exactly backwards.
        reason = NfcMagicIso15693WriteFailReasonUidUnexpected;
    } else if(result->gen1_attempted && !result->used_gen1) {
        // The opt-in gen1 sequence went out and the UID did NOT verify. Blocks 56/57/62/63
        // are overwritten either way, so this outranks the mode-specific reasons too --
        // the user needs to know what was spent, not just that it didn't work. The
        // used_gen1 term matters: a gen1 clone whose UID DID take and then lost every data
        // block is the "Only the UID" failure below, not a gen1 UID failure.
        reason = NfcMagicIso15693WriteFailReasonGen1Failed;
    } else if(instance->iso15693_mode == NfcMagicIso15693ModeWriteUid) {
        // A Write-UID has no source blocks, so blocks_total is 0 for an unrelated reason
        // and must not fall through to the empty-source test below.
        reason = NfcMagicIso15693WriteFailReasonNotMagic;
    } else if(instance->iso15693_mode == NfcMagicIso15693ModeWipe) {
        reason = NfcMagicIso15693WriteFailReasonNothingWiped;
    } else if(result->blocks_total == 0) {
        reason = NfcMagicIso15693WriteFailReasonEmptySource;
    } else if(result->failed_count >= result->blocks_total) {
        reason = NfcMagicIso15693WriteFailReasonNothingCloned;
    } else {
        reason = NfcMagicIso15693WriteFailReasonNotMagic;
    }
    nfc_magic_scene_iso15693_write_show_result(instance, reason);
}

void nfc_magic_scene_iso15693_write_on_enter(void* context) {
    NfcMagicApp* instance = context;

    instance->write_progress_current = 0;
    instance->write_progress_total = 0; // the poller tells

    // A Write UID doesn't need the card that was scanned
    nfc_magic_app_show_card_search(
        instance, instance->iso15693_mode != NfcMagicIso15693ModeWriteUid);
    nfc_magic_app_blink_start(instance);

    instance->iso15693_poller = iso15693_poller_alloc(instance->nfc);
    // CONSUME the grant: it is for THIS run, not for the mode. Retry re-enters this scene
    // directly, so a grant left standing writes 56/57/62/63 on whatever card is then on the coil
    // -- and Retry does not re-identify the card. Clear it above the branches, not in them: the
    // wipe arm never reads it and would otherwise pass it on.
    const bool force_gen1 = instance->iso15693_force_gen1;
    instance->iso15693_force_gen1 = false;
    if(instance->iso15693_mode == NfcMagicIso15693ModeWriteUid) {
        // Write a hand-entered UID, no source image. gen2 first; the opt-in gen1 retry re-enters
        // this scene with the grant set, exactly as the clone does.
        if(force_gen1) {
            iso15693_poller_start_write_uid_gen1(
                instance->iso15693_poller,
                instance->iso15693_target_uid,
                nfc_magic_scene_iso15693_write_poller_callback,
                instance);
        } else {
            iso15693_poller_start_write_uid(
                instance->iso15693_poller,
                instance->iso15693_target_uid,
                nfc_magic_scene_iso15693_write_poller_callback,
                instance);
        }
    } else if(instance->iso15693_mode == NfcMagicIso15693ModeWipe) {
        // Zero every data block on the card (no source file).
        iso15693_poller_start_wipe(
            instance->iso15693_poller, nfc_magic_scene_iso15693_write_poller_callback, instance);
    } else {
        // Clone the loaded ISO15693 image onto the magic card. The gen2 attempt runs first;
        // if the user opted into the destructive gen1 retry on the "Not a gen2 card" screen
        // (iso15693_force_gen1), run that instead.
        const Iso15693_3Data* source =
            nfc_device_get_data(instance->source_dev, NfcProtocolIso15693_3);
        if(force_gen1) {
            iso15693_poller_start_clone_gen1(
                instance->iso15693_poller,
                source,
                nfc_magic_scene_iso15693_write_poller_callback,
                instance);
        } else {
            iso15693_poller_start_clone(
                instance->iso15693_poller,
                source,
                nfc_magic_scene_iso15693_write_poller_callback,
                instance);
        }
    }
}

bool nfc_magic_scene_iso15693_write_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        consumed = true;
        if(event.event == NfcMagicCustomEventCardDetected) {
            nfc_magic_scene_iso15693_write_show_progress(instance);
        } else if(event.event == NfcMagicCustomEventCardLost) {
            nfc_magic_scene_iso15693_write_show_result(
                instance, NfcMagicIso15693WriteFailReasonCardLost);
        } else if(event.event == NfcMagicCustomEventWorkerSuccess) {
            nfc_magic_scene_iso15693_write_show_success(instance);
        } else if(event.event == NfcMagicCustomEventWorkerPartial) {
            nfc_magic_scene_iso15693_write_show_partial(instance);
        } else if(event.event == NfcMagicCustomEventWorkerFail) {
            nfc_magic_scene_iso15693_write_show_fail(instance);
        } else if(event.event == NfcMagicCustomEventIso15693NotGen2) {
            // gen2 left the UID unchanged -> offer the opt-in gen1 retry on a dedicated screen.
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneIso15693Gen1Optin);
        } else {
            consumed = false;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        nfc_magic_app_update_progress(instance);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        // Once a card has been found, Back is swallowed until the poller reports an outcome.
        //
        // Back cannot abort a write: leaving this scene runs on_exit -> iso15693_poller_stop ->
        // furi_thread_join, which waits for the worker to finish whatever it is doing. Measured on
        // an ISO15693 wipe: the key-down arrives, the GUI thread sits in the join, the worker runs
        // the sweep to completion, and only then does the view change. So the write happens either
        // way; leaving would only discard the report.
        //
        // Worse for a clone, which has a NfcCommandReset between the UID write and the data pass. Back
        // landing in that gap leaves the card carrying a new UID and reprogrammed geometry with none of
        // the source's data -- the "Only the UID" state the nothing_cloned screen exists to warn about,
        // reached silently, and at the very start of the write, which is exactly when someone who has
        // changed their mind presses Back.
        //
        // Swallowing Back is only safe where the write is guaranteed to report an outcome. Here it is:
        // once a card is found every callback reaches the write step, whose passes are time-limited and
        // whose verify states give up after ISO15693_POLLER_VERIFY_POLLS.
        //
        // The card-search phase is untouched: nothing has been written there, and the poller checks for a
        // stop before its first frame, so Back still leaves. (A Back in the few ms between that check
        // and the screen changing is too late, and the write runs.) Any terminal outcome releases the
        // button.
        consumed = nfc_magic_app_is_working(instance);
    }

    return consumed;
}

void nfc_magic_scene_iso15693_write_on_exit(void* context) {
    NfcMagicApp* instance = context;

    iso15693_poller_stop(instance->iso15693_poller);
    iso15693_poller_free(instance->iso15693_poller);
    instance->iso15693_poller = NULL;
    nfc_magic_app_blink_stop(instance);
}
