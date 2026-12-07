#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR

/** 编辑器工具：删除指定目录中、所选蓝图都没有引用到的资源。入口在主菜单「工具」。 */
class FUnusedAssetCleaner
{
public:
	static void Open();
};

#endif
