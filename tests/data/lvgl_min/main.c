/* LVGL 最小工程验证：桩显示驱动 + lv_init + 一个 label，验证受控资产与配置头
 * 能真编译链接。无电路板：flush_cb 写内存帧缓冲，不接真实屏幕（真机运行属 R 类）。
 * 本夹具只验证工具链/资产可用性，不做硬件行为断言。 */
#include "lvgl.h"

static lv_color_t g_buf[64 * 64];

static void stub_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
    (void)area;   /* 桩驱动：不接真实屏幕 */
    (void)color_p;
    lv_disp_flush_ready(drv);
}

void Reset_Handler(void);

int main(void)
{
    lv_init();

    static lv_disp_draw_buf_t draw_buf;
    static lv_disp_drv_t disp_drv;
    lv_disp_draw_buf_init(&draw_buf, g_buf, NULL, 64 * 64);
    lv_disp_drv_init(&disp_drv);
    disp_drv.draw_buf = &draw_buf;
    disp_drv.flush_cb = stub_flush;
    disp_drv.hor_res = 64;
    disp_drv.ver_res = 64;
    lv_disp_drv_register(&disp_drv);

    lv_obj_t *label = lv_label_create(lv_scr_act());
    lv_label_set_text(label, "Hi");

    for (;;) {
        lv_timer_handler();
    }
    return 0;
}

/* CMSIS 设备/startup 未提供，最小工程只需给复位向量留入口；仅验证编译链接。 */
__attribute__((section(".isr_vector"), used)) void (*const vector_table[])(void) = {
    (void (*)(void))0x20005000, /* initial SP */
    Reset_Handler,
};

void Reset_Handler(void)
{
    main();
    for (;;) {}
}
