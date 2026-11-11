/* SPDX-License-Identifier: GPL-3.0-or-later */
/* vita-elf-create appends SCE module/import data to the first LOAD segment.
 * Keep one unmapped page before writable data, even when text ends just
 * before a page boundary. A location-counter gap does not extend LOAD 0.
 */
SECTIONS
{
  . = ALIGN(0x1000) + 0x1000;
}
INSERT BEFORE .init_array;
