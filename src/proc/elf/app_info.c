#include "app_info.h"
#include "../../../compiler/sdk/lib/app/app_manifest.h"
#include "display/display.h"
#include "proc/proc.h"

static char *manifest_string(const char *address, char *buffer, uint32_t rodata_addr, uint32_t rodata_offset, uint32_t rodata_size)
{
	uint32_t pointer = (uint32_t)(uintptr_t)address;
	uint32_t offset;
	char *value;
	if (pointer < rodata_addr)
		return 0;
	offset = pointer - rodata_addr;
	if (offset >= rodata_size)
		return 0;
	value = buffer + rodata_offset + offset;
	if (!memchr(value, 0, rodata_size - offset))
		return 0;
	return value;
}

static int display_app_manifest(AppMetadata *metadata, char *buffer, uint32_t rodata_addr, uint32_t rodata_offset, uint32_t rodata_size)
{
	char *name = manifest_string(metadata->name, buffer, rodata_addr, rodata_offset, rodata_size);
	char *author = manifest_string(metadata->author, buffer, rodata_addr, rodata_offset, rodata_size);
	char *description = manifest_string(metadata->description, buffer, rodata_addr, rodata_offset, rodata_size);
	if (!name || !author || !description)
		return 1;
	int version_major = (int)metadata->version;
	int version_minor = (int)((metadata->version - version_major) * 100);
	log("\tmagic:\t\t\t%s\n", 0, (metadata->end_magic == metadata->magic && metadata->magic == APP_MANIFEST_MAGIC) ? "valid" : "invalid");
	log("\tversion:\t\t%i.%-2i\n", 0, version_major, version_minor);
	log("\tname:\t\t\t%s\n", 0, name);
	log("\tauthor:\t\t\t%s\n", 0, author);
	log("\tdescription:\t\t%s\n", 0, description);
	log("\ticon_size:\t\t%lu\n", 0, metadata->icon_size);
	log("\ticon_offset:\t\t%p\n", 0, metadata->icon);
	return 0;
}

int parse_app_info(elf_header_32 *header, char *buffer, uint32_t file_size, t_section_info **section_detail)
{
	elf_section_header_32 *sh_table;
	elf_section_header_32 *shstr;
	elf_header_identification *identification_header;
	AppMetadata metadata = {0};
	uint32_t shoff;
	uint16_t shentsize;
	uint16_t shnum;
	uint16_t shstrndx;
	uint32_t shstr_offset;
	uint32_t shstr_size;
	uint32_t rodata_offset = 0;
	uint32_t rodata_addr = 0;
	uint32_t rodata_size = 0;
	uint16_t detail_count = 0;
	int appmeta_found = 0;

	if (!header || !buffer || !section_detail)
		return 1;
	identification_header = &header->IDENTIFICATION;
	if (identification_header->ENDIANNESS != 1)
		return 1;
	shoff = u32(header->SECTIONS_TABLE_OFFSET);
	shentsize = u16(header->SECTION_TABLE_ENTRY_SIZE);
	shnum = u16(header->SECTION_TABLE_ENTRY_COUNT);
	shstrndx = u16(header->SECTION_TABLE_INDEX);
	if (!shnum || shentsize < sizeof(elf_section_header_32) || shoff >= file_size ||
		(uint64_t)shoff + (uint64_t)shnum * shentsize > file_size || shstrndx >= shnum)
		return 1;

	sh_table = (elf_section_header_32 *)(buffer + shoff);
	shstr = (elf_section_header_32 *)((char *)sh_table + (uint32_t)shstrndx * shentsize);
	shstr_offset = u32(shstr->OFFSET);
	shstr_size = u32(shstr->SIZE);
	if ((uint64_t)shstr_offset + shstr_size > file_size)
		return 1;

	*section_detail = calloc(shnum + 1, sizeof(t_section_info));
	if (!*section_detail)
		return 1;

	for (uint16_t i = 0; i < shnum; i++)
	{
		elf_section_header_32 *sh = (elf_section_header_32 *)((char *)sh_table + (uint32_t)i * shentsize);
		uint32_t name_offset = u32(sh->NAME);
		uint32_t section_offset = u32(sh->OFFSET);
		uint32_t section_size = u32(sh->SIZE);
		char *name;
		if (name_offset >= shstr_size || !memchr(buffer + shstr_offset + name_offset, 0, shstr_size - name_offset) ||
			(section_size && (uint64_t)section_offset + section_size > file_size))
			goto invalid;
		name = buffer + shstr_offset + name_offset;
		if (!section_size)
			continue;
		if (detail_count >= shnum)
			goto invalid;
		(*section_detail)[detail_count].name = name;
		(*section_detail)[detail_count].start_offset = u32(sh->ADDR);
		(*section_detail)[detail_count].size = section_size;
		(*section_detail)[detail_count].type = u32(sh->TYPE);
		(*section_detail)[detail_count].flags = u32(sh->FLAGS);
		detail_count++;
		if (!strcmp(name, ".appmeta"))
		{
			if (section_size != sizeof(metadata))
				goto invalid;
			memcpy(&metadata, buffer + section_offset, sizeof(metadata));
			appmeta_found = 1;
		}
		else if (!strcmp(name, ".rodata"))
		{
			rodata_addr = u32(sh->ADDR);
			rodata_offset = section_offset;
			rodata_size = section_size;
		}
	}
	if (appmeta_found && rodata_size)
		return display_app_manifest(&metadata, buffer, rodata_addr, rodata_offset, rodata_size);
	return 1;

invalid:
	kfree(*section_detail);
	*section_detail = 0;
	return 1;
}
