// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58：档案注册表。生成器/模板目录只通过这里选档案，自己不做型号判断。
// 新增系列（如 F4）= 实现一份 ICoreProfile，再在 all() 里加一行 —— 这就是
// M58 验收"加 F4 只加档案、生成器不改"的落点。

#include "core_profile.h"

#include "cm0_air001_profile.h"
#include "cm0_py32f030_profile.h"
#include "cm0_py32f003_profile.h"
#include "cm0_py32f040_profile.h"
#include "cm0_cw32f030_profile.h"
#include "cm4_n32g430_profile.h"
#include "cm0_f0_profile.h"
#include "cm0_g0_profile.h"
#include "cm0_c0_profile.h"
#include "cm0_l0_profile.h"
#include "cm23_gd32e23_profile.h"
#include "cm33_l5_profile.h"
#include "cm33_u5_profile.h"
#include "cm33_h5_profile.h"
#include "cm7_f7_profile.h"
#include "cm7_h7_profile.h"
#include "cm3_f1_profile.h"
#include "cm3_f2_profile.h"
#include "cm3_gd32f1x0_profile.h"
#include "cm3_gd32f10x_profile.h"
#include "cm4_gd32f30x_profile.h"
#include "cm4_at32f403_profile.h"
#include "cm3_apm32e1_profile.h"
#include "cm3_apm32f1_profile.h"
#include "cm3_air32f103_profile.h"
#include "cm3_mm32f103_profile.h"
#include "cm3_hk32f103a_profile.h"
#include "cm3_ch32f103_profile.h"
#include "cm3_ch32f203_profile.h"
#include "cm0_swm181_profile.h"
#include "cm0_swm190_profile.h"
#include "cm0_swm201_profile.h"
#include "cm0_swm211_profile.h"
#include "cm0_swm260_profile.h"
#include "cm4_swm320_profile.h"
#include "cm33_swm341_profile.h"
#include "cm4_f4_profile.h"
#include "cm4_gd32f4_profile.h"
#include "cm4_hc32f460_profile.h"

namespace McuPack::Domain {

QVector<const ICoreProfile *> CoreProfileCatalog::all()
{
    // 档案是无状态策略对象（纯数据 + 纯函数），用函数内 static const 复用一份即可。
    static const CM3F1Profile cm3f1;
    static const CM3F2Profile cm3f2;
    static const CM3Gd32f1x0Profile cm3gd32f1x0;
    static const CM3Gd32f10xProfile cm3gd32f10x;
    static const CM4Gd32f30xProfile cm4gd32f30x;
    static const CM4At32f403Profile cm4at32f403;
    static const CM3Apm32e1Profile cm3apm32e1;
    static const CM3Apm32f1Profile cm3apm32f1;
    static const CM3Air32f103Profile cm3air32f103;
    static const CM3Mm32f103Profile cm3mm32f103;
    static const CM3Hk32f103aProfile cm3hk32f103a;
    static const CM3Ch32f103Profile cm3ch32f103;
    static const CM3Ch32f203Profile cm3ch32f203;
    static const CM0Swm181Profile cm0swm181;
    static const CM0Swm190Profile cm0swm190;
    static const CM0Swm201Profile cm0swm201;
    static const CM0Swm211Profile cm0swm211;
    static const CM0Swm260Profile cm0swm260;
    static const CM4Swm320Profile cm4swm320;
    static const CM33Swm341Profile cm33swm341;
    static const CM4F4Profile cm4f4;
    static const CM4Gd32f4Profile cm4gd32f4;
    static const CM4Hc32F460Profile cm4hc32f460;
    static const CM0Air001Profile cm0air001;
    static const CM0Py32f030Profile cm0py32f030;
    static const CM0Py32f003Profile cm0py32f003;
    static const CM0Py32f040Profile cm0py32f040;
    static const CM0Cw32f030Profile cm0cw32f030;
    static const CM4N32g430Profile cm4n32g430;
    static const CM0F0Profile cm0f0;
    static const CM0G0Profile cm0g0;
    static const CM0C0Profile cm0c0;
    static const CM0L0Profile cm0l0;
    static const CM7F7Profile cm7f7;
    static const CM7H7Profile cm7h7;
    static const CM23Gd32e23Profile cm23gd32e23;
    static const CM33L5Profile cm33l5;
    static const CM33U5Profile cm33u5;
    static const CM33H5Profile cm33h5;
    return {&cm3f1, &cm3f2, &cm3gd32f1x0, &cm3gd32f10x, &cm4gd32f30x, &cm4at32f403, &cm3apm32e1, &cm3apm32f1, &cm3air32f103, &cm3mm32f103, &cm3hk32f103a, &cm3ch32f103, &cm3ch32f203, &cm0swm181, &cm0swm190, &cm0swm201, &cm0swm211, &cm0swm260, &cm4swm320, &cm33swm341, &cm4f4, &cm4gd32f4, &cm4hc32f460, &cm0air001, &cm0py32f030, &cm0py32f003, &cm0py32f040, &cm0cw32f030, &cm4n32g430, &cm0f0, &cm0g0, &cm0c0, &cm0l0,
            &cm7f7, &cm7h7, &cm23gd32e23, &cm33l5, &cm33u5, &cm33h5};
}

const ICoreProfile *CoreProfileCatalog::forDevice(const DeviceDescriptor &dev)
{
    for (const ICoreProfile *p : all()) {
        if (p->evaluate(dev).matches)
            return p;
    }
    return nullptr;
}

QStringList CoreProfileCatalog::ids()
{
    QStringList out;
    for (const ICoreProfile *p : all())
        out << p->id();
    return out;
}

} // namespace McuPack::Domain