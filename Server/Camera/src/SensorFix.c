#include <stdint.h>

#if defined(OV5647)
// Declare the ov5647 detection entry point compiled in your custom library
extern void *ov5647_detect(void *config);

// Inject the sensor entry table directly into standard .rodata.
// This prevents creating a 3rd flash segment and satisfies the linker symbols.
__asm__(
    ".section .rodata\n"
    ".align 4\n"
    ".global __esp_cam_sensor_detect_fn_array_start\n"
    "__esp_cam_sensor_detect_fn_array_start:\n"
    "    .word ov5647_detect\n"  /* Function pointer to ov5647_detect */
    "    .word 1\n"              /* Port: 1 = ESP_CAM_SENSOR_MIPI_CSI */
    "    .half 0x36\n"           /* SCCB / I2C Address: 0x36 */
    "    .zero 2\n"              /* Alignment padding (12 bytes total) */
    ".global __esp_cam_sensor_detect_fn_array_end\n"
    "__esp_cam_sensor_detect_fn_array_end:\n"
);
#elif defined(SC2336)
extern void *sc2336_detect(void *config);
__asm__(
    ".section .rodata\n"
    ".align 4\n"
    ".global __esp_cam_sensor_detect_fn_array_start\n"
    "__esp_cam_sensor_detect_fn_array_start:\n"
    "    .word sc2336_detect\n"
    "    .word 1\n"
    "    .half 0x30\n"
    "    .zero 2\n"
    ".global __esp_cam_sensor_detect_fn_array_end\n"
    "__esp_cam_sensor_detect_fn_array_end:\n"
);
#elif defined(OV9281)
extern void *ov9281_detect(void *config);
__asm__(
    ".section .rodata\n"
    ".align 4\n"
    ".global __esp_cam_sensor_detect_fn_array_start\n"
    "__esp_cam_sensor_detect_fn_array_start:\n"
    "    .word ov9281_detect\n"
    "    .word 1\n"
    "    .half 0x60\n"
    "    .zero 2\n"
    ".global __esp_cam_sensor_detect_fn_array_end\n"
    "__esp_cam_sensor_detect_fn_array_end:\n"
);
#endif