ENTRY(_start)
SECTIONS {
	. = 0x80000000;
	.text : { *(.start) *(.text*) }
	.rodata : { *(.rodata*) *(.srodata*) }
	.data : ALIGN(16) { *(.data*) __global_pointer$ = . + 0x800; *(.sdata*) }
	.bss (NOLOAD) : ALIGN(16) { *(.sbss*) *(.bss*) *(COMMON) }
	. = ALIGN(16); stack_low = .; . += 65536; stack_top = .;
	_end = .;
}
