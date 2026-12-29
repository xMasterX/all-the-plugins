#pragma once

typedef enum {
    SubGhzCustomEventSceneDeleteSuccess = 100, // numbers under 100 are the rows of Config
    SubGhzCustomEventSceneSaveName,
    SubGhzCustomEventSceneSaveSuccess,
    SubGhzCustomEventSceneNeedSavingNext,
    SubGhzCustomEventSceneSettingRepeater,

    SubGhzCustomEventViewReceiverOK,
    SubGhzCustomEventViewReceiverOKLong,
    SubGhzCustomEventViewReceiverOKRelease,
    SubGhzCustomEventViewReceiverConfig,
    SubGhzCustomEventViewReceiverOffDisplay,
    SubGhzCustomEventViewReceiverUnlock,

    SubGhzCustomEventViewRepeaterStart,
    SubGhzCustomEventViewRepeaterStop,
} SubGhzCustomEvent;
