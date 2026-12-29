#include "nfc_magic_plugin.h"

#include "../nfc_magic_api_table.h"
#include "../scenes/nfc_magic_scene.h"

#include <flipper_application/flipper_application.h>
#include <flipper_application/plugins/composite_resolver.h>
#include <loader/firmware_api/firmware_api.h>

#define TAG "NfcMagicPlugin"

#define NFC_MAGIC_PLUGIN_PATH_SIZE (64)

struct NfcMagicPluginLoader {
    Storage* storage;
    CompositeApiResolver* resolver;
    FlipperApplication* application; // NULL when nothing is loaded
    NfcMagicPluginId id;
    const NfcMagicPlugin* plugin;
};

static const char* const nfc_magic_plugin_names[NfcMagicPluginIdNum] = {
    [NfcMagicPluginIdScan] = "scan",
    [NfcMagicPluginIdGen1] = "gen1",
    [NfcMagicPluginIdGen2] = "gen2",
    [NfcMagicPluginIdGen4] = "gen4",
    [NfcMagicPluginIdUscuidUl] = "uscuid_ul",
    [NfcMagicPluginIdIso15693] = "iso15693",
};

NfcMagicPluginLoader* nfc_magic_plugin_loader_alloc(Storage* storage) {
    furi_assert(storage);

    NfcMagicPluginLoader* instance = malloc(sizeof(NfcMagicPluginLoader));
    instance->storage = storage;
    instance->resolver = composite_api_resolver_alloc();
    composite_api_resolver_add(instance->resolver, firmware_api_interface);
    composite_api_resolver_add(instance->resolver, nfc_magic_api_interface);
    return instance;
}

void nfc_magic_plugin_loader_free(NfcMagicPluginLoader* instance) {
    furi_assert(instance);

    nfc_magic_plugin_loader_unload(instance);
    composite_api_resolver_free(instance->resolver);
    free(instance);
}

static NfcMagicPluginError
    nfc_magic_plugin_loader_map(FlipperApplication* application, const char* path) {
    const FlipperApplicationPreloadStatus preload_status =
        flipper_application_preload(application, path);
    if(preload_status != FlipperApplicationPreloadStatusSuccess) {
        FURI_LOG_E(
            TAG, "%s: %s", path, flipper_application_preload_status_to_string(preload_status));
        return (preload_status == FlipperApplicationPreloadStatusNotEnoughMemory) ?
                   NfcMagicPluginErrorMemory :
                   NfcMagicPluginErrorFile;
    }

    const FlipperApplicationLoadStatus load_status =
        flipper_application_map_to_memory(application);
    if(load_status != FlipperApplicationLoadStatusSuccess) {
        FURI_LOG_E(TAG, "%s: %s", path, flipper_application_load_status_to_string(load_status));
        // Too little memory has no status of its own here. By now the file proved to be a good one, so
        // that is what an unknown error is.
        return (load_status == FlipperApplicationLoadStatusMissingImports) ?
                   NfcMagicPluginErrorFile :
                   NfcMagicPluginErrorMemory;
    }

    const FlipperAppPluginDescriptor* descriptor =
        flipper_application_plugin_get_descriptor(application);
    if(!descriptor || strcmp(descriptor->appid, NFC_MAGIC_PLUGIN_APP_ID) != 0 ||
       descriptor->ep_api_version != NFC_MAGIC_PLUGIN_API_VERSION) {
        FURI_LOG_E(TAG, "%s: not a plugin of this app", path);
        return NfcMagicPluginErrorFile;
    }
    return NfcMagicPluginErrorNone;
}

NfcMagicPluginError
    nfc_magic_plugin_loader_load(NfcMagicPluginLoader* instance, NfcMagicPluginId id) {
    furi_assert(instance);
    furi_check(id > NfcMagicPluginIdNone && id < NfcMagicPluginIdNum);

    if(instance->application && instance->id == id) return NfcMagicPluginErrorNone;

    // First, so the new one can have the memory
    nfc_magic_plugin_loader_unload(instance);

    char path[NFC_MAGIC_PLUGIN_PATH_SIZE];
    snprintf(
        path,
        sizeof(path),
        APP_ASSETS_PATH("plugins/nfc_magic_%s.fal"),
        nfc_magic_plugin_names[id]);
    FlipperApplication* application = flipper_application_alloc(
        instance->storage, composite_api_resolver_get(instance->resolver));
    const NfcMagicPluginError error = nfc_magic_plugin_loader_map(application, path);
    if(error != NfcMagicPluginErrorNone) {
        flipper_application_free(application);
        return error;
    }

    instance->application = application;
    instance->id = id;
    instance->plugin = flipper_application_plugin_get_descriptor(application)->entry_point;
    nfc_magic_scene_add_plugin(instance->plugin);
    return NfcMagicPluginErrorNone;
}

void nfc_magic_plugin_loader_unload(NfcMagicPluginLoader* instance) {
    furi_assert(instance);

    if(!instance->application) return;

    nfc_magic_scene_remove_plugin(instance->plugin);
    flipper_application_free(instance->application);
    instance->application = NULL;
    instance->plugin = NULL;
}

const NfcMagicPlugin* nfc_magic_plugin_loader_get(const NfcMagicPluginLoader* instance) {
    furi_assert(instance);
    furi_check(instance->plugin);

    return instance->plugin;
}
