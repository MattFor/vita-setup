/* vita-elf-create puts its table behind the code. Without this gap it crashes when the code ends close to a boundary of 64 KiB. */
SECTIONS
{
	. = . + 0x1000;
}
INSERT AFTER .eh_frame;
