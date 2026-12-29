#pragma once

typedef enum {
    SubGhzCustomEventSceneDeleteSuccess = 100,
    SubGhzCustomEventSceneSaveName,
    SubGhzCustomEventSceneSaveSuccess,
    SubGhzCustomEventSceneNeedSavingNext,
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
} SubGhzCustomEvent;
