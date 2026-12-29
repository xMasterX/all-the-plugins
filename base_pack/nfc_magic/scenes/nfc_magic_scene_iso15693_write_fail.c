#include "../nfc_magic_app_i.h"
#include "../magic/protocols/iso15693/iso15693_info.h"

// How a clone, wipe or Write UID of an NfcV card ended: the scene state is a
// NfcMagicIso15693WriteFailReason. A verdict has a head and two short lines, so this shows the one thing
// that matters most. Details has the rest.

// How many blocks succeeded, saturating at zero. Four of the screens need that figure and all of them
// take it as a subtraction, so the reason it cannot be a bare one lives here.
//
// The total and the deduction are counted independently, whichever pair a caller passes.
// blocks_total has three forms and its contract is in the header rather than restated here -- a
// restatement of a three-way contract is exactly what drifts. The deduction varies too: the clone
// passes failed_count plus over_capacity, not failed_count alone.
//
// So the two are not halves of one count, and they can disagree: the tail-drop's keep branch can count
// a proven-present block as failed while blocks_total stops at the highest block the card proved,
// rendering "0 of 20 clear, 44 not" -- the example that branch describes in its own comment. That
// is guarded where it happens, in the sweep; this is what reaches the user if the guard fails. The
// counts are unsigned, so an inversion would otherwise print near 65535.
static uint16_t nfc_magic_iso15693_blocks_ok(uint16_t total, uint16_t bad) {
    return (total >= bad) ? (uint16_t)(total - bad) : 0;
}

// Is re-running the write the right next action? A run the clock cut may have left real data above the
// cut -- on a wipe that is the privacy failure the sweep exists to remove, and on a clone it is simply
// the rest of the image -- as good a claim on Retry as a card that left mid-write. The keys in on_enter
// and the way out in on_event both need this answer.
static bool
    nfc_magic_scene_iso15693_write_fail_is_retryable(NfcMagicApp* instance, uint32_t reason) {
    return reason == NfcMagicIso15693WriteFailReasonCardLost ||
           reason == NfcMagicIso15693WriteFailReasonWipeStopped ||
           // A wipe that never learned the card's geometry sent nothing, and another try may learn it.
           (reason == NfcMagicIso15693WriteFailReasonNothingWiped &&
            instance->iso15693_result.blocks_advertised == 0) ||
           // A cut clone, which has no reason code of its own -- it stays on the ordinary partial
           // screen, so the flag is the only thing that distinguishes it there. Re-running is the only
           // thing that CAN write the blocks above the cut, which is a better claim on Retry than the
           // blocks below it have: those were tried and refused. It is not a promise, though -- see
           // pass_truncated -- and the Details note has to say so, because the button cannot.
           (reason == NfcMagicIso15693WriteFailReasonPartial &&
            instance->iso15693_result.pass_truncated);
}

// Does this outcome have anything behind "Details"?
//
// Why it is not simply failed_count: a partial whose only problem is the gen1 data loss or a rejected
// AFI/DSFID has zero failed blocks, and the summary shows only its highest-priority qualifier, so the
// lower one would be reachable nowhere. UID-changed is here because it PRE-EMPTS the partial reason
// code -- without it a wipe that both moved the UID and left blocks uncleared names them nowhere.
static bool
    nfc_magic_scene_iso15693_write_fail_has_details(NfcMagicApp* instance, uint32_t reason) {
    const Iso15693PollerResult* result = &instance->iso15693_result;
    switch((NfcMagicIso15693WriteFailReason)reason) {
    case NfcMagicIso15693WriteFailReasonOverCapacity:
    case NfcMagicIso15693WriteFailReasonCloneComplete:
        return true;
    case NfcMagicIso15693WriteFailReasonPartial:
        // pass_truncated on its own qualifies: on a cut clone the summary's "Not written" count mixes
        // refused blocks with never-attempted ones, and the scroll view is the only place that can
        // separate them.
        return result->failed_count > 0 || (result->used_gen1 && result->gen1_data_lost) ||
               result->identity_failed || result->pass_truncated;
    case NfcMagicIso15693WriteFailReasonWipeStopped:
        // Always: the blocks above the cut were never attempted, so they carry no bitmap bits and the
        // scroll view is the only place that fact can be stated.
        return true;
    case NfcMagicIso15693WriteFailReasonWipeUidChanged:
        return result->failed_count > 0 || result->pass_truncated;
    case NfcMagicIso15693WriteFailReasonCardLost:
        // Only what a lost run still knows about the UID, once it had written to 56/57: a wipe that saw
        // it move, or a read-back that never came. uid_verified is a wipe's flag, always false on a
        // clone.
        return result->uid_changed || (result->uid_recheck && !result->uid_verified);
    case NfcMagicIso15693WriteFailReasonNotMagic:
    case NfcMagicIso15693WriteFailReasonNothingWiped:
    case NfcMagicIso15693WriteFailReasonEmptySource:
    case NfcMagicIso15693WriteFailReasonNothingCloned:
    case NfcMagicIso15693WriteFailReasonUidUnexpected:
    case NfcMagicIso15693WriteFailReasonGen1Failed:
    case NfcMagicIso15693WriteFailReasonUidUnverifiable:
    case NfcMagicIso15693WriteFailReasonWipeComplete:
        return false;
    case NfcMagicIso15693WriteFailReasonUnset:
        break;
    }
    // No default, so -Wswitch (in -Wall, with -Werror) makes a reason added without an answer here a
    // build error. Unset, or a value outside the enum, is a caller that entered this scene without
    // setting a reason.
    furi_crash("iso15693 write-fail: no reason");
}

// Is there still a use for this card's menu? Not once the card took data or changed its UID: it isn't the
// one that was scanned any more, so that ends with Finish and leads to the start.
static bool
    nfc_magic_scene_iso15693_write_fail_is_finished(NfcMagicApp* instance, uint32_t reason) {
    if(nfc_magic_scene_iso15693_write_fail_is_retryable(instance, reason)) return false;
    switch((NfcMagicIso15693WriteFailReason)reason) {
    case NfcMagicIso15693WriteFailReasonOverCapacity:
    case NfcMagicIso15693WriteFailReasonCloneComplete:
    case NfcMagicIso15693WriteFailReasonWipeComplete:
    case NfcMagicIso15693WriteFailReasonPartial:
    case NfcMagicIso15693WriteFailReasonNothingCloned:
    case NfcMagicIso15693WriteFailReasonWipeUidChanged:
    case NfcMagicIso15693WriteFailReasonUidUnexpected:
        return true;
    default:
        return false;
    }
}

static void nfc_magic_scene_iso15693_write_fail_set_uid(MagicModel* model, const uint8_t* uid) {
    nfc_magic_text_uid(model->message.line2, MAGIC_TEXT_SIZE, uid, ISO15693_3_UID_SIZE);
}

// A clean wipe, with what it covered. The sweep's length is measured, not assumed: it stops at the
// highest block the card answered for, which can be short of the card's claim or past it, see
// blocks_advertised. So both figures, and no verdict: a card that claims 66 blocks and has 64 is a
// normal, undamaged card.
static void nfc_magic_scene_iso15693_write_fail_set_wipe_complete(
    const Iso15693PollerResult* result,
    MagicModel* model) {
    model->title = "Wiped";
    magic_model_set_message(model, InkGlyphCheck, NULL, NULL, NULL);
    snprintf(model->message.head, MAGIC_TEXT_SIZE, "%u blocks clear", result->blocks_total);
    snprintf(
        model->message.line1, MAGIC_TEXT_SIZE, "The card claims %u.", result->blocks_advertised);
    // The wipe itself finished, only the identity check did not run
    if(!result->uid_verified) {
        strlcpy(model->message.line2, "UID not checked again", MAGIC_TEXT_SIZE);
    }
}

// The clock stopped the sweep. The block it names is the cut, not blocks_total, which is a count and
// can be far below it. No "of N" either: the sweep goes past the count that the card claims, so the
// cut can be above it. Details says which side it fell on.
static void nfc_magic_scene_iso15693_write_fail_set_wipe_stopped(
    const Iso15693PollerResult* result,
    MagicModel* model) {
    model->title = "Partly wiped";
    magic_model_set_message(model, InkGlyphCross, "Out of time", NULL, NULL);
    snprintf(model->message.line1, MAGIC_TEXT_SIZE, "Stopped at block %u.", result->cut_block);
    const uint16_t cleared =
        nfc_magic_iso15693_blocks_ok(result->blocks_total, result->failed_count);
    if(result->failed_count) {
        snprintf(
            model->message.line2,
            MAGIC_TEXT_SIZE,
            "%u clear, %u not",
            cleared,
            result->failed_count);
    } else {
        snprintf(model->message.line2, MAGIC_TEXT_SIZE, "%u clear", cleared);
    }
}

// All the data is on the card, and one note, in this order: what is left of the user's data, then the
// card's size, then what it says of itself, then a gen1 card's four registers. Details has them all.
static void nfc_magic_scene_iso15693_write_fail_set_clone_complete(
    const Iso15693PollerResult* result,
    MagicModel* model) {
    char* line1 = model->message.line1;
    char* line2 = model->message.line2;
    if(result->residue_found) {
        strlcpy(line1, "Older data is left in", MAGIC_TEXT_SIZE);
        snprintf(
            line2, MAGIC_TEXT_SIZE, "blocks %u to %u", result->residue_first, result->residue_last);
    } else if(result->holds_more) {
        // Both are counts: a count against the top block's number would invite an off-by-one
        snprintf(line1, MAGIC_TEXT_SIZE, "The card claims %u", result->card_blocks);
        snprintf(line2, MAGIC_TEXT_SIZE, "but holds %u blocks", result->survey_top + 1);
    } else if(result->memory_differs || result->ic_ref_differs) {
        strlcpy(line1, "The card still says", MAGIC_TEXT_SIZE);
        if(result->memory_differs && result->ic_ref_differs) {
            snprintf(
                line2,
                MAGIC_TEXT_SIZE,
                "%u blocks, IC ref %02X",
                result->card_blocks,
                result->card_ic_ref);
        } else if(result->memory_differs) {
            snprintf(line2, MAGIC_TEXT_SIZE, "%u blocks", result->card_blocks);
        } else {
            snprintf(line2, MAGIC_TEXT_SIZE, "IC ref %02X", result->card_ic_ref);
        }
    } else {
        // A gen1 clone whose file reached those four with nothing there: no loss, but a reader gets
        // no block where the file had one
        strlcpy(line1, "56, 57, 62, 63 hold the", MAGIC_TEXT_SIZE);
        strlcpy(line2, "UID on gen1, not data", MAGIC_TEXT_SIZE);
    }
}

// Some blocks would not take, or a gen1 clone's file held data at 56/57/62/63, or the AFI/DSFID did not
// take. The counts and one qualifier, the most telling first.
static void nfc_magic_scene_iso15693_write_fail_set_partial(
    const Iso15693PollerResult* result,
    bool is_wipe,
    MagicModel* model) {
    // The empty blocks past the card's end are among those not written
    const uint16_t bad = result->failed_count + result->over_capacity;
    const uint16_t total = result->blocks_total;

    model->title = is_wipe ? "Partly wiped" : "Partly written";
    magic_model_set_message(model, InkGlyphCross, NULL, NULL, NULL);
    snprintf(
        model->message.head,
        MAGIC_TEXT_SIZE,
        "%u of %u blocks",
        nfc_magic_iso15693_blocks_ok(total, bad),
        total);
    if(bad) {
        snprintf(
            model->message.line1,
            MAGIC_TEXT_SIZE,
            is_wipe ? "%u not cleared" : "%u not written",
            bad);
    } else {
        strlcpy(model->message.line1, "All data is written", MAGIC_TEXT_SIZE);
    }

    char* line2 = model->message.line2;
    if(!bad && result->used_gen1 && result->gen1_data_lost) {
        // No block failed, but the four that a gen1 card has no room for were not empty in the file.
        // blocks_total leaves them out, so "60 of 60" would say that nothing is missing.
        snprintf(model->message.head, MAGIC_TEXT_SIZE, "%u blocks written", total);
        strlcpy(model->message.line1, "No room for the data of", MAGIC_TEXT_SIZE);
        strlcpy(line2, "blocks 56, 57, 62, 63", MAGIC_TEXT_SIZE);
    } else if(result->pass_truncated) {
        // A cut clone. First, since most of the count above is then blocks that nothing was sent to
        snprintf(line2, MAGIC_TEXT_SIZE, "Out of time at block %u", result->cut_block);
    } else if(result->capacity_confirmed && result->failed_count > 0) {
        // An unbroken run at the top of the card: it is smaller than the file
        strlcpy(line2, "The card is too small", MAGIC_TEXT_SIZE);
    } else if(result->used_gen1 && result->gen1_data_lost) {
        snprintf(model->message.line1, MAGIC_TEXT_SIZE, "%u not written,", bad);
        strlcpy(line2, "nor 56, 57, 62, 63", MAGIC_TEXT_SIZE);
    } else if(result->identity_failed) {
        strlcpy(line2, "AFI, DSFID not set", MAGIC_TEXT_SIZE);
    }
}

// Not one block acknowledged a zero. A gen1 card can still have moved its UID without a word, and no one
// checks that here, see the wiped == 0 exit in iso15693_poller_write_step.
static void nfc_magic_scene_iso15693_write_fail_set_nothing_wiped(
    const Iso15693PollerResult* result,
    MagicModel* model) {
    model->title = "Not wiped";
    magic_model_set_message(
        model, InkGlyphCross, "Nothing cleared", "The card refused", "every block");
    if(result->pass_truncated) {
        // A card that refuses every write but answers reads is the one the time limit is for
        snprintf(model->message.line2, MAGIC_TEXT_SIZE, "every block up to %u", result->cut_block);
    } else if(result->blocks_advertised == 0) {
        strlcpy(model->message.line1, "The card didn't tell", MAGIC_TEXT_SIZE);
        strlcpy(model->message.line2, "its size", MAGIC_TEXT_SIZE);
    }
}

// A lost card gets no other report, so what the run had already sent is named here. An opt-in gen1 run
// writes four blocks of any tag, and the UID of a gen1 one. Any other UID write, or a wipe that saw the
// UID move, leaves a card that may answer to a new UID -- and Retry cannot say so: a Write UID that did
// land is then refused as the card's own.
static void nfc_magic_scene_iso15693_write_fail_set_card_lost(
    const Iso15693PollerResult* result,
    bool is_wipe,
    MagicModel* model) {
    model->title = is_wipe ? "Not wiped" : "Not written";
    if(result->gen1_attempted && !result->used_gen1) {
        magic_model_set_message(
            model, InkGlyphCross, "Card removed", "56, 57, 62, 63 and the", "UID may have changed");
    } else if(result->uid_sent || result->uid_changed) {
        magic_model_set_message(
            model, InkGlyphCross, "Card removed", "Its UID may have", "changed already");
    } else {
        magic_model_set_message(
            model, InkGlyphCross, "Card removed", "Before the end.", "Put it back, then retry");
    }
}

void nfc_magic_scene_iso15693_write_fail_on_enter(void* context) {
    NfcMagicApp* instance = context;

    const Iso15693PollerResult* result = &instance->iso15693_result;
    const bool is_wipe = (instance->iso15693_mode == NfcMagicIso15693ModeWipe);
    const uint32_t reason =
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneIso15693WriteFail);

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenMessage, "Not written", nfc_magic_app_get_card_name(instance));
    switch((NfcMagicIso15693WriteFailReason)reason) {
    case NfcMagicIso15693WriteFailReasonWipeComplete:
        nfc_magic_scene_iso15693_write_fail_set_wipe_complete(result, model);
        break;
    case NfcMagicIso15693WriteFailReasonWipeStopped:
        nfc_magic_scene_iso15693_write_fail_set_wipe_stopped(result, model);
        break;
    case NfcMagicIso15693WriteFailReasonCloneComplete:
        model->title = "Written";
        magic_model_set_message(
            model, InkGlyphCheck, furi_string_get_cstr(instance->file_name), NULL, NULL);
        nfc_magic_scene_iso15693_write_fail_set_clone_complete(result, model);
        break;
    case NfcMagicIso15693WriteFailReasonOverCapacity:
        // The file is larger than the card, and what didn't fit was empty
        model->title = "Written";
        magic_model_set_message(
            model, InkGlyphCheck, furi_string_get_cstr(instance->file_name), NULL, NULL);
        snprintf(
            model->message.line1,
            MAGIC_TEXT_SIZE,
            "Fits %u of %u blocks,",
            nfc_magic_iso15693_blocks_ok(result->blocks_total, result->over_capacity),
            result->blocks_total);
        snprintf(
            model->message.line2, MAGIC_TEXT_SIZE, "the top %u were empty", result->over_capacity);
        break;
    case NfcMagicIso15693WriteFailReasonPartial:
        nfc_magic_scene_iso15693_write_fail_set_partial(result, is_wipe, model);
        break;
    case NfcMagicIso15693WriteFailReasonNothingWiped:
        nfc_magic_scene_iso15693_write_fail_set_nothing_wiped(result, model);
        break;
    case NfcMagicIso15693WriteFailReasonNothingCloned:
        // A reader that asks only for the UID takes the card, one that reads its memory does not
        model->title = "Partly written";
        magic_model_set_message(model, InkGlyphCross, "Only the UID", "No block took data", NULL);
        break;
    case NfcMagicIso15693WriteFailReasonWipeUidChanged:
        // In practice a gen1 card, whose 56/57 are its UID (#255). Without the UID it answers to now
        // the card is as good as lost. Blocks can be left uncleared too, so the counts come first.
        model->title = (result->failed_count || result->pass_truncated) ? "Partly wiped" : "Wiped";
        magic_model_set_message(model, InkGlyphUnknown, "The UID changed", NULL, NULL);
        snprintf(
            model->message.line1,
            MAGIC_TEXT_SIZE,
            "%u of %u clear. UID:",
            nfc_magic_iso15693_blocks_ok(result->blocks_total, result->failed_count),
            result->blocks_total);
        nfc_magic_scene_iso15693_write_fail_set_uid(model, result->uid_readback);
        break;
    case NfcMagicIso15693WriteFailReasonUidUnexpected:
        // It did respond to a magic command, so it is magic, see uid_unexpected. A clone can find this
        // out after its data was written, so the title can't say that nothing was.
        model->title = "Wrong UID";
        magic_model_set_message(
            model,
            InkGlyphUnknown,
            (instance->iso15693_mode == NfcMagicIso15693ModeWriteUid) ? "Not the one you set" :
                                                                        "Not the file's UID",
            "It is magic, but now",
            NULL);
        nfc_magic_scene_iso15693_write_fail_set_uid(model, result->uid_readback);
        break;
    case NfcMagicIso15693WriteFailReasonGen1Failed:
        // Most likely an ordinary tag that took the four writes, see gen1_attempted
        magic_model_set_message(
            model, InkGlyphCross, "Not a gen1 card", "56, 57, 62, 63 may be", "overwritten");
        break;
    case NfcMagicIso15693WriteFailReasonUidUnverifiable:
        // Any tag passes a read-back of the UID it already has, see uid_unverifiable
        magic_model_set_message(
            model,
            InkGlyphUnknown,
            "Same UID as before",
            "It would prove nothing.",
            "Try another one");
        break;
    case NfcMagicIso15693WriteFailReasonEmptySource:
        magic_model_set_message(model, InkGlyphCross, "Empty file", "It has no data blocks", NULL);
        break;
    case NfcMagicIso15693WriteFailReasonCardLost:
        nfc_magic_scene_iso15693_write_fail_set_card_lost(result, is_wipe, model);
        break;
    case NfcMagicIso15693WriteFailReasonNotMagic:
        magic_model_set_message(
            model, InkGlyphCross, "Not a magic card", "It keeps its own UID", NULL);
        break;
    case NfcMagicIso15693WriteFailReasonUnset:
        furi_crash("iso15693 write-fail: no reason");
    }

    // The tone has to agree with the verdict, a cut sweep's included
    const bool is_success = (model->message.glyph == InkGlyphCheck);
    model->left = nfc_magic_scene_iso15693_write_fail_is_finished(instance, reason) ? "Finish" :
                                                                                      "Back";
    if(nfc_magic_scene_iso15693_write_fail_is_retryable(instance, reason)) model->ok = "Retry";
    if(nfc_magic_scene_iso15693_write_fail_has_details(instance, reason)) model->right = "Details";
    nfc_magic_app_show_screen(instance);

    notification_message(
        instance->notifications, is_success ? &sequence_success : &sequence_error);
}

bool nfc_magic_scene_iso15693_write_fail_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventOk) {
        // Retry: back to the write scene, which re-runs the write on enter.
        consumed = scene_manager_previous_scene(instance->scene_manager);
    } else if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventRight) {
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneIso15693PartialDetails);
        consumed = true;
    } else if(
        event.type == SceneManagerEventTypeBack ||
        (event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventLeft)) {
        const uint32_t reason =
            scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneIso15693WriteFail);
        if(nfc_magic_scene_iso15693_write_fail_is_finished(instance, reason)) {
            nfc_magic_app_switch_to_start(instance);
        } else {
            nfc_magic_app_switch_to_card_menu(instance);
        }
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_iso15693_write_fail_on_exit(void* context) {
    // The scene state stays: the "Details" round-trip comes back here and has to find the reason.
    UNUSED(context);
}
