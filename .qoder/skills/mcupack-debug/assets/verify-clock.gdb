set confirm off
set pagination off
target extended-remote localhost:@PORT@
monitor reset halt
break led_init
continue
printf "SystemCoreClock=%u (F1@72MHz expect 72000000)\n", SystemCoreClock
printf "clock_failed=%u (expect 0)\n", g_mcupack_clock_failed
delete breakpoints
detach
quit