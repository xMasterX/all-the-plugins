#pragma once

typedef enum {
    SubGhzCustomEventSceneDeleteSuccess = 100,
    SubGhzCustomEventSceneSaveName,
    SubGhzCustomEventSceneSaveSuccess,
    SubGhzCustomEventSceneSettingRepeater,
    SubGhzCustomEventSceneSettingRemoveDuplicates,
    SubGhzCustomEventSceneSettingGps,
    SubGhzCustomEventSceneSettingLock,
    SubGhzCustomEventSceneSettingResetToDefault,

    SubGhzCustomEventViewReceiverOK,
    SubGhzCustomEventViewReceiverOKLong,
    SubGhzCustomEventViewReceiverOKRelease,
    SubGhzCustomEventViewReceiverConfig,
    SubGhzCustomEventViewReceiverOffDisplay,
    SubGhzCustomEventViewReceiverUnlock,
    SubGhzCustomEventViewReceiverDeleteItem,

    SubGhzCustomEventViewRepeaterStart,
    SubGhzCustomEventViewRepeaterStop,

    SubGhzCustomEventAutosave, // whatever screen is open
} SubGhzCustomEvent;
