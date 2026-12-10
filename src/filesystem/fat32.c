#include "filesystem/filesystem.h"
#include "filesystem/fat32.h"
#include "stdlib.h"

#define FAT_CACHE_ENTRIES			64
#define CLUSTER_CACHE_ENTRIES		8

#define FAT32_EOC					0x0FFFFFFFU
#define FAT32_DIR_ENTRY_SIZE		32U
#define FAT32_MAX_CLUSTER_SECTORS	128U
#define FAT32_MAX_CLUSTER_BYTES		(SECTOR_SIZE * FAT32_MAX_CLUSTER_SECTORS)

#define FAT32_BOOT_SIG_OFF			(SECTOR_SIZE - 2)
#define FAT32_PART_ENTRY0_OFF		446U
#define FAT32_PART_LBA_OFF			8U

#define BPB_BYTSPERSEC_OFF			11U
#define BPB_SECPERCLUS_OFF			13U
#define BPB_RSVDSECCNT_OFF			14U
#define BPB_NUMFATS_OFF				16U
#define BPB_ROOTENTCNT_OFF			17U
#define BPB_TOTSEC16_OFF			19U
#define BPB_FATSZ16_OFF				22U
#define BPB_TOTSEC32_OFF			32U
#define BPB_FATSZ32_OFF				36U
#define BPB_ROOTCLUS_OFF			44U

#define DIR_NAME_OFF				0U
#define DIR_ATTR_OFF				11U
#define DIR_FSTCLUSHI_OFF			20U
#define DIR_FSTCLUSLO_OFF			26U
#define DIR_FILESIZE_OFF			28U

#define FAT32_ATTR_DIRECTORY		0x10U
#define FAT32_ATTR_LFN				0x0FU
#define FAT32_LFN_SEQ_LAST			0x40U
#define FAT32_LFN_MAX_ENTRIES		20U
#define FAT32_LFN_MAX_LEN			(FAT32_LFN_MAX_ENTRIES * 13U + 1U)

static const uint8_t g_lfn_char_off[13] = {1,3,5,7,9,14,16,18,20,22,24,28,30};

typedef struct s_fat32_info
{
	uint32_t	fat_start;
	uint32_t	data_start;
	uint32_t	root_cluster;
	uint32_t	fat_size;
	uint8_t		num_fats;
	uint8_t		sectors_per_cluster;
	uint8_t		mounted;
}	FAT32_Info;

static FAT32_Info	fat32;
static uint8_t		__attribute__((aligned(4))) g_cluster_buf[FAT32_MAX_CLUSTER_BYTES];

typedef struct
{
	uint32_t lba;
	uint8_t data[SECTOR_SIZE] __attribute__((aligned(4)));
	uint8_t valid;
	uint8_t dirty;
	uint32_t age;
}	FAT_CacheEntry;



typedef struct
{
	uint32_t cluster;
	uint8_t data[FAT32_MAX_CLUSTER_BYTES];
	uint8_t valid;
	uint8_t dirty;
	uint32_t age;
}	ClusterCache;

static ClusterCache		cluster_cache[CLUSTER_CACHE_ENTRIES];
static uint32_t			cluster_cache_clock;
static FAT_CacheEntry	fat_cache[FAT_CACHE_ENTRIES];
static uint32_t			fat_cache_clock = 0;

static uint8_t *fat_get_sector(uint32_t lba)
{
	uint32_t i;
	uint32_t oldest = 0;
	uint32_t oldest_age = 0xFFFFFFFF;

	for (i = 0; i < FAT_CACHE_ENTRIES; i++)
	{
		if (fat_cache[i].valid && fat_cache[i].lba == lba)
		{
			fat_cache[i].age = ++fat_cache_clock;
			return fat_cache[i].data;
		}
	}

	// find victim
	for (i = 0; i < FAT_CACHE_ENTRIES; i++)
	{
		if (!fat_cache[i].valid)
		{
			oldest = i;
			break;
		}

		if (fat_cache[i].age < oldest_age)
		{
			oldest_age = fat_cache[i].age;
			oldest = i;
		}
	}

	// flush victim only
	if (fat_cache[oldest].valid && fat_cache[oldest].dirty)
	{
		if (block_write_multi(
			fat_cache[oldest].lba,
			1,
			fat_cache[oldest].data) != 0)
			return 0;
	}

	// load one sector
	if (block_read_multi(lba, 1, fat_cache[oldest].data) != 0)
	{
		fat_cache[oldest].valid = 0;
		return 0;
	}

	fat_cache[oldest].lba = lba;
	fat_cache[oldest].valid = 1;
	fat_cache[oldest].dirty = 0;
	fat_cache[oldest].age = ++fat_cache_clock;

	return fat_cache[oldest].data;
}

static uint16_t mem_read16(const uint8_t *vp)
{
	const volatile uint8_t *p = vp;
	return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static void mem_write16(uint8_t *vp, uint16_t v)
{
	volatile uint8_t *p = vp;
	p[0] = (uint8_t)(v & 0xFF);
	p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static void mem_write32(uint8_t *vp, uint32_t v)
{
	volatile uint8_t *p = vp;
	p[0] = (uint8_t)(v & 0xFF);
	p[1] = (uint8_t)((v >> 8) & 0xFF);
	p[2] = (uint8_t)((v >> 16) & 0xFF);
	p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static uint32_t mem_read32(const uint8_t *vp)
{
	const volatile uint8_t *p = vp;
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int	is_pow2_u32(uint32_t value)
{
	return (value != 0 && (value & (value - 1U)) == 0);
}

static uint32_t	cluster_bytes(void)
{
	return (uint32_t)fat32.sectors_per_cluster * SECTOR_SIZE;
}

static int	fat32_ready(void)
{
	if (!fat32.mounted)
		return 0;
	if (fat32.sectors_per_cluster == 0)
		return 0;
	if (fat32.sectors_per_cluster > FAT32_MAX_CLUSTER_SECTORS)
		return 0;
	if (fat32.root_cluster < 2)
		return 0;
	return 1;
}

static uint32_t	fat32_max_clusters(void)
{
	uint32_t	total_fat_entries;

	if (!fat32_ready() || fat32.fat_size == 0)
		return 0;

	total_fat_entries = (fat32.fat_size * SECTOR_SIZE) / 4U;
	return total_fat_entries - 1;
}

uint32_t	fat32_cluster_to_lba(uint32_t cluster)
{
	if (!fat32_ready() || cluster < 2)
		return 0;

	uint64_t lba = (uint64_t)fat32.data_start + (uint64_t)(cluster - 2) * fat32.sectors_per_cluster;
	return (uint32_t)lba;
}

static int	parse_bpb(uint32_t lba)
{
	uint32_t			rsvd_sec_cnt;
	uint32_t			num_fats;
	uint32_t			root_ent_cnt;
	uint32_t			fat_sz16;
	uint32_t			fat_sz32;
	uint32_t			root_clus;
	uint32_t			bytes_per_sec;
	uint32_t			sec_per_clus;
	uint32_t			tot_sec16;
	uint32_t			tot_sec32;
	uint32_t			total_sectors;
	uint32_t			data_sectors;
	uint32_t			cluster_count;

	fat32.mounted = 0;

	uint8_t	*boot_sector = fat_get_sector(lba);
	if (boot_sector == 0)
		return -1;

	if (boot_sector[FAT32_BOOT_SIG_OFF] != 0x55 || boot_sector[FAT32_BOOT_SIG_OFF + 1] != 0xAA)
		return -1;

	bytes_per_sec = mem_read16(&boot_sector[BPB_BYTSPERSEC_OFF]);
	sec_per_clus = boot_sector[BPB_SECPERCLUS_OFF];
	rsvd_sec_cnt = mem_read16(&boot_sector[BPB_RSVDSECCNT_OFF]);
	num_fats = boot_sector[BPB_NUMFATS_OFF];
	root_ent_cnt = mem_read16(&boot_sector[BPB_ROOTENTCNT_OFF]);
	fat_sz16 = mem_read16(&boot_sector[BPB_FATSZ16_OFF]);
	tot_sec16 = mem_read16(&boot_sector[BPB_TOTSEC16_OFF]);
	tot_sec32 = mem_read32(&boot_sector[BPB_TOTSEC32_OFF]);
	fat_sz32 = mem_read32(&boot_sector[BPB_FATSZ32_OFF]);
	root_clus = mem_read32(&boot_sector[BPB_ROOTCLUS_OFF]);

	if (bytes_per_sec != SECTOR_SIZE || !is_pow2_u32(sec_per_clus)
		|| sec_per_clus > FAT32_MAX_CLUSTER_SECTORS
		|| rsvd_sec_cnt == 0 || num_fats == 0
		|| root_ent_cnt != 0 || fat_sz16 != 0
		|| fat_sz32 == 0 || root_clus < 2)
		return -1;

	total_sectors = (tot_sec16 != 0) ? tot_sec16 : tot_sec32;
	if (total_sectors == 0)
		return -1;

	if (rsvd_sec_cnt + (num_fats * fat_sz32) >= total_sectors)
		return -1;

	data_sectors = total_sectors - (rsvd_sec_cnt + (num_fats * fat_sz32));
	cluster_count = data_sectors / sec_per_clus;
	if (cluster_count < 65525U)
		return -1;
	if (root_clus >= cluster_count + 2U)
		return -1;

	fat32.sectors_per_cluster = (uint8_t)sec_per_clus;
	fat32.num_fats = (uint8_t)num_fats;
	fat32.fat_size = fat_sz32;
	fat32.fat_start = lba + rsvd_sec_cnt;
	fat32.root_cluster = root_clus;
	fat32.data_start = fat32.fat_start + (num_fats * fat_sz32);
	fat32.mounted = 1;

	return 0;
}

static int fat32_write_cluster(uint32_t cluster, const uint8_t *buffer)
{
	uint32_t lba;

	if (!buffer || !fat32_ready() || cluster < 2)
		return -1;

	lba = fat32_cluster_to_lba(cluster);
	if (lba == 0)
		return -1;

	for (uint32_t i = 0; i < CLUSTER_CACHE_ENTRIES; i++)
	{
		if (cluster_cache[i].valid && cluster_cache[i].cluster == cluster)
		{
			memcpy(cluster_cache[i].data, (uint8_t *)buffer, cluster_bytes());
			cluster_cache[i].dirty = 0;
			cluster_cache[i].age = ++cluster_cache_clock;
			break;
		}
	}

	if (block_write_multi(lba, fat32.sectors_per_cluster, buffer) != 0)
		return -1;
	return 0;
}

void fat32_sync(void)
{
	uint32_t i;

	for (i = 0; i < FAT_CACHE_ENTRIES; i++)
	{
		if (fat_cache[i].valid && fat_cache[i].dirty)
		{
			block_write_multi(fat_cache[i].lba, 1, fat_cache[i].data);
			fat_cache[i].dirty = 0;
		}
	}
}

static int	fat32_set_fat_entry(uint32_t cluster, uint32_t value)
{
	uint32_t	fat_offset;
	uint32_t	sector_off;
	uint32_t	byte_off;
	uint32_t	fat_index;
	uint32_t	lba;

	if (!fat32_ready() || cluster < 2)
		return -1;

	fat_offset = cluster * 4U;
	sector_off = fat_offset / SECTOR_SIZE;
	byte_off = fat_offset % SECTOR_SIZE;
	for (fat_index = 0; fat_index < fat32.num_fats; fat_index++)
	{
		lba = fat32.fat_start + fat_index * fat32.fat_size + sector_off;

		uint8_t *tmp = fat_get_sector(lba);
		if (tmp == 0)
			return -1;

		uint32_t old = mem_read32(tmp + byte_off);
		mem_write32(tmp + byte_off, (old & 0xF0000000U) | (value & 0x0FFFFFFFU));
		for (uint32_t i = 0; i < FAT_CACHE_ENTRIES; i++)
		{
			if (fat_cache[i].valid && fat_cache[i].data == tmp)
			{
				fat_cache[i].dirty = 1;
				break;
			}
		}
	}
	//fat32_sync();
	return 0;
}

static int fat32_find_free_cluster(uint32_t *cluster_out)
{
	uint32_t max_entries;
	uint32_t cluster;
	uint32_t fat_sector;
	uint32_t byte_off;
	uint32_t value;

	if (!cluster_out || !fat32_ready())
		return -1;

	max_entries = (fat32.fat_size * SECTOR_SIZE) / 4U;
	for (cluster = 2; cluster < max_entries; cluster++)
	{
		fat_sector = fat32.fat_start + (cluster * 4U) / SECTOR_SIZE;
		byte_off = (cluster * 4U) % SECTOR_SIZE;
		uint8_t	*tmp = fat_get_sector(fat_sector);
		if (tmp == 0)
			return -1;
		value = mem_read32(tmp + byte_off) & 0x0FFFFFFFU;
		if (value == 0)
		{
			*cluster_out = cluster;
			return 0;
		}
	}
	return -1;
}

static int fat32_allocate_cluster_after(uint32_t prev_cluster, uint32_t *new_cluster_out)
{
	uint32_t new_cluster;

	if (!new_cluster_out || !fat32_ready() || prev_cluster < 2)
		return -1;

	if (fat32_find_free_cluster(&new_cluster) != 0)
		return -1;
	if (new_cluster < 2 || new_cluster > fat32_max_clusters())
		return -1;

	bzero(g_cluster_buf, cluster_bytes());
	if (fat32_set_fat_entry(prev_cluster, new_cluster) != 0)
		return -1;

	if (fat32_set_fat_entry(new_cluster, FAT32_EOC) != 0)
	{
		fat32_set_fat_entry(prev_cluster, FAT32_EOC);
		return -1;
	}

	if (fat32_write_cluster(new_cluster, g_cluster_buf) != 0)
	{
		fat32_set_fat_entry(prev_cluster, FAT32_EOC);
		fat32_set_fat_entry(new_cluster, 0);
		return -1;
	}

	*new_cluster_out = new_cluster;
	return 0;
}

int	fat32_read_cluster(uint32_t cluster, uint8_t *buffer)
{

	uint32_t	lba;
	uint32_t	cbytes;
	uint32_t	i;
	uint32_t	victim;
	uint32_t	oldest_age;

	if (!buffer || !fat32_ready() || cluster < 2)
		return -1;

	lba = fat32_cluster_to_lba(cluster);
	if (lba == 0)
		return -1;

	cbytes = cluster_bytes();

	// hit
	for (i = 0; i < CLUSTER_CACHE_ENTRIES; i++)
	{
		if (cluster_cache[i].valid && cluster_cache[i].cluster == cluster)
		{
			memcpy(buffer, cluster_cache[i].data, cbytes);
			return 0;
		}
	}

	// first invalid or oldest
	victim = 0;
	oldest_age = 0xFFFFFFFF;
	for (i = 0; i < CLUSTER_CACHE_ENTRIES; i++)
	{
		if (!cluster_cache[i].valid)
		{
			victim = i;
			break;
		}
		if (cluster_cache[i].age < oldest_age)
		{
			oldest_age = cluster_cache[i].age;
			victim = i;
		}
	}

	// writeback if dirty
	if (cluster_cache[victim].valid && cluster_cache[victim].dirty)
	{
		if (fat32_write_cluster(cluster_cache[victim].cluster, cluster_cache[victim].data) != 0)
			return -1;
		cluster_cache[victim].dirty = 0;
	}



	if (block_read_multi(lba, fat32.sectors_per_cluster, cluster_cache[victim].data) != 0)
		return -1;

	cluster_cache[victim].cluster = cluster;
	cluster_cache[victim].valid = 1;
	cluster_cache[victim].dirty = 0;
	cluster_cache[victim].age = ++cluster_cache_clock;

	memcpy(buffer, cluster_cache[victim].data, cbytes);
	return 0;
}




int	fat32_get_next_cluster(uint32_t cluster, uint32_t *next)
{
	uint32_t	fat_sector;
	uint32_t	offset;
	uint32_t	value;
	uint32_t	max_clusters;

	if (!next || !fat32_ready() || cluster < 2)
		return -1;

	max_clusters = fat32_max_clusters();

	if (cluster > max_clusters)
		return -1;

	fat_sector = fat32.fat_start + (cluster * 4U) / SECTOR_SIZE;
	offset = (cluster * 4U) % SECTOR_SIZE;

	uint8_t *sector = fat_get_sector(fat_sector);
	if (!sector)
		return -1;

	value = mem_read32(&sector[offset]) & 0x0FFFFFFF;
	if (value >= 0x0FFFFFF8)
	{
		*next = 0;
		return 0;
	}

	if (value < 2 || value > max_clusters)
		return -1;

	*next = value;
	return 0;
}



static int	fat32_create_dir_entry(uint32_t dir_cluster, const uint8_t name83[11], uint32_t first_cluster,
	uint8_t attrs)
{
	uint32_t	cluster;
	uint32_t	entries;
	uint32_t	i;
	uint8_t		*entry;
	uint32_t	hops;
	uint32_t	max_clusters;

	if (!name83 || first_cluster < 2 || !fat32_ready() || dir_cluster < 2)
		return -1;

	cluster = dir_cluster;
	hops = 0;
	max_clusters = fat32_max_clusters();
	while (cluster)
	{
		if (max_clusters == 0 || hops++ >= max_clusters)
			return -1;
		if (fat32_read_cluster(cluster, g_cluster_buf) != 0)
			return -1;

		entries = cluster_bytes() / FAT32_DIR_ENTRY_SIZE;
		for (i = 0; i < entries; i++)
		{
			entry = &g_cluster_buf[i * FAT32_DIR_ENTRY_SIZE];

			if (entry[DIR_NAME_OFF] == 0x00 || entry[DIR_NAME_OFF] == 0xE5)
			{
				bzero(entry, FAT32_DIR_ENTRY_SIZE);
				memcpy(entry + DIR_NAME_OFF, name83, 11);
				entry[DIR_ATTR_OFF] = attrs;
				mem_write16(entry + DIR_FSTCLUSHI_OFF, (uint16_t)(first_cluster >> 16));
				mem_write16(entry + DIR_FSTCLUSLO_OFF, (uint16_t)(first_cluster & 0xFFFF));
				mem_write32(entry + DIR_FILESIZE_OFF, 0);

				return fat32_write_cluster(cluster, g_cluster_buf);
			}
		}

		if (fat32_get_next_cluster(cluster, &cluster) != 0)
			return -1;
	}

	return -1;
}

static void lfn_fill(const uint8_t *lfn_entry, char *buf, uint32_t seq_1based)
{
	uint32_t	base;
	uint32_t	k;
	uint8_t		lo;

	base = (seq_1based - 1U) * 13U;
	for (k = 0; k < 13U; k++)
	{
		lo = lfn_entry[g_lfn_char_off[k]];
		if (lo == 0x00U || lo == 0xFFU)
			buf[base + k] = '\0';
		else
			buf[base + k] = (char)lo;
	}
}

static int lfn_match(const char *lfn_buf, const char *comp)
{
	uint32_t i = 0;
	if (!lfn_buf || !comp)
		return 0;

	while (lfn_buf[i] && comp[i])
	{
		if (toupper(lfn_buf[i]) != toupper(comp[i]))
			return 0;
		i++;
	}

	return (lfn_buf[i] == '\0' && comp[i] == '\0');
}



static int	fat32_name_to_83(const char *name, uint8_t out[11])
{
	uint32_t	i;
	uint32_t	base_len;
	uint32_t	ext_len;
	uint32_t	pos;

	if (!name)
		return -1;

	if (name[0] == '/')
		name++;

	for (i = 0; i < 11; i++)
		out[i] = ' ';

	base_len = 0;
	ext_len = 0;
	pos = 0;
	while (name[pos] && name[pos] != '.' && name[pos] != '/')
	{
		if (base_len >= 8)
			return -1;
		out[base_len++] = (uint8_t)toupper(name[pos]);
		pos++;
	}

	if (name[pos] == '/')
		return -1;

	if (name[pos] == '.')
	{
		pos++;
		while (name[pos] && name[pos] != '/')
		{
			if (ext_len >= 3)
				return -1;
			out[8 + ext_len] = (uint8_t)toupper(name[pos]);
			ext_len++;
			pos++;
		}
		if (name[pos] == '/')
			return -1;
	}

	return 0;
}

static int	fat32_name_match(const uint8_t entry_name[11], const char *filename)
{
	uint8_t		name83[11];
	uint32_t	i;

	if (fat32_name_to_83(filename, name83) < 0)
		return 0;
	for (i = 0; i < 11; i++)
	{
		if (entry_name[i] != name83[i])
			return 0;
	}
	return 1;
}

static int fat32_search_dir(uint32_t start_cluster, const char *name, FAT32_File *out)
{
	uint32_t	cluster;
	uint32_t	hops;
	uint32_t	max_clusters;
	uint32_t	entries;
	uint32_t	i;
	uint8_t		*entry;
	uint8_t		attr;
	uint8_t		seq;
	char		lfn_buf[FAT32_LFN_MAX_LEN];
	int			lfn_valid;

	if (!name || !out || !fat32_ready())
		return 0;

	bzero((uint8_t *)lfn_buf, FAT32_LFN_MAX_LEN);
	lfn_valid = 0;
	cluster = start_cluster;
	hops = 0;
	max_clusters = fat32_max_clusters();

	while (cluster)
	{
		if (max_clusters == 0 || hops++ >= max_clusters)
			return 0;
		if (fat32_read_cluster(cluster, g_cluster_buf) != 0)
			return 0;

		entries = cluster_bytes() / FAT32_DIR_ENTRY_SIZE;
		for (i = 0; i < entries; i++)
		{
			entry = &g_cluster_buf[i * FAT32_DIR_ENTRY_SIZE];

			if (entry[DIR_NAME_OFF] == 0x00)
				return 0;
			if (entry[DIR_NAME_OFF] == 0xE5)
			{
				lfn_valid = 0;
				continue;
			}

			attr = entry[DIR_ATTR_OFF];

			if (attr == FAT32_ATTR_LFN)
			{
				seq = entry[0];
				if (seq & FAT32_LFN_SEQ_LAST)
				{
					bzero((uint8_t *)lfn_buf, FAT32_LFN_MAX_LEN);
					lfn_valid = 1;
				}
				if (lfn_valid)
				{
					uint8_t seq_num = seq & 0x3FU;
					if (seq_num >= 1U && seq_num <= FAT32_LFN_MAX_ENTRIES)
						lfn_fill(entry, lfn_buf, seq_num);
				}
				continue;
			}

			if (attr & 0x08U)
			{
				lfn_valid = 0;
				continue;
			}

			{
				int matched = 0;
				if (lfn_valid && lfn_buf[0] != '\0')
					matched = lfn_match(lfn_buf, name);
				if (!matched)
					matched = fat32_name_match(entry + DIR_NAME_OFF, name);

				if (matched)
				{
					out->first_cluster = ((uint32_t)mem_read16(entry + DIR_FSTCLUSHI_OFF) << 16) | mem_read16(entry + DIR_FSTCLUSLO_OFF);
					if (out->first_cluster == 0 && (attr & FAT32_ATTR_DIRECTORY))
						out->first_cluster = fat32.root_cluster;
					if (!(attr & FAT32_ATTR_DIRECTORY))
					{
						if (out->first_cluster < 2 || out->first_cluster >= fat32_max_clusters())
						{
							out->first_cluster = 0;
							return 0;
						}
					}
					out->size = mem_read32(entry + DIR_FILESIZE_OFF);
					out->pos = 0;
					out->dir_cluster = cluster;
					out->dir_index = i;
					out->is_dir = (attr & FAT32_ATTR_DIRECTORY) ? 1U : 0U;
					return 1;
				}
			}
			lfn_valid = 0;
		}
		if (fat32_get_next_cluster(cluster, &cluster) != 0)
			return 0;
	}
	return 0;
}

static int	fat32_update_dir_entry(FAT32_File *file)
{
	uint32_t	entries;
	uint8_t		*entry;

	if (!file || file->dir_cluster < 2 || !fat32_ready())
		return -1;
	if (fat32_read_cluster(file->dir_cluster, g_cluster_buf) != 0)
		return -1;
	entries = cluster_bytes() / FAT32_DIR_ENTRY_SIZE;
	if (file->dir_index >= entries)
		return -1;
	entry = &g_cluster_buf[file->dir_index * FAT32_DIR_ENTRY_SIZE];
	if (entry[DIR_NAME_OFF] == 0x00 || entry[DIR_NAME_OFF] == 0xE5)
		return -1;
	mem_write16(entry + DIR_FSTCLUSHI_OFF, (uint16_t)(file->first_cluster >> 16));
	mem_write16(entry + DIR_FSTCLUSLO_OFF, (uint16_t)(file->first_cluster & 0xFFFF));
	mem_write32(entry + DIR_FILESIZE_OFF, file->size);
	return fat32_write_cluster(file->dir_cluster, g_cluster_buf);
}

static int	fat32_free_cluster_chain(uint32_t first_cluster)
{
	uint32_t cluster;
	uint32_t next;
	uint32_t max_clusters;
	uint32_t hops;

	if (!fat32_ready() || first_cluster < 2)
		return -1;

	cluster = first_cluster;
	max_clusters = fat32_max_clusters();
	hops = 0;
	while (cluster)
	{
		if (hops++ >= max_clusters)
			return -1;
		if (fat32_get_next_cluster(cluster, &next) != 0)
			return -1;
		if (fat32_set_fat_entry(cluster, 0) != 0)
			return -1;
		cluster = next;
	}
	return 0;
}

static int	fat32_delete_dir_entry(FAT32_File *file)
{
	uint32_t	entries;
	uint32_t	i;
	uint8_t		*entry;

	if (!file || file->dir_cluster < 2 || !fat32_ready())
		return (-1);
	if (fat32_read_cluster(file->dir_cluster, g_cluster_buf) != 0)
		return (-1);
	entries = cluster_bytes() / FAT32_DIR_ENTRY_SIZE;
	if (file->dir_index >= entries)
		return (-1);
	entry = &g_cluster_buf[file->dir_index * FAT32_DIR_ENTRY_SIZE];
	if (entry[DIR_NAME_OFF] == 0x00 || entry[DIR_NAME_OFF] == 0xE5)
		return (-1);
	entry[DIR_NAME_OFF] = 0xE5;
	i = file->dir_index;
	while (i > 0)
	{
		uint8_t seq;

		i--;
		entry = &g_cluster_buf[i * FAT32_DIR_ENTRY_SIZE];
		if (entry[DIR_NAME_OFF] == 0x00 || entry[DIR_NAME_OFF] == 0xE5 || entry[DIR_ATTR_OFF] != FAT32_ATTR_LFN)
			break;
		seq = entry[0];
		entry[DIR_NAME_OFF] = 0xE5;
		if (seq & FAT32_LFN_SEQ_LAST)
			break;
	}
	return fat32_write_cluster(file->dir_cluster, g_cluster_buf);
}

int	fat32_delete(const char *path)
{
	FAT32_File	file;

	file = fat32_open(path);
	if (file.first_cluster == 0)
		return (-1);
	if (file.is_dir)
    	return -1;
	if (fat32_free_cluster_chain(file.first_cluster) != 0)
		return (-1);
	if (fat32_delete_dir_entry(&file) != 0)
		return (-1);
	return (0);
}

int	fat32_read_root_file(const char *filename, uint8_t *buffer)
{
	FAT32_File	file;

	file = fat32_open(filename);
	if (file.first_cluster == 0)
		return -1;
	return fat32_read(&file, buffer, file.size);
}

FAT32_File	fat32_open(const char *path)
{
	FAT32_File	file;
	FAT32_File	found;
	uint32_t	cur_cluster;
	char		comp[256];
	uint32_t	comp_len;

	file = (FAT32_File){0};
	if (!path || !fat32_ready())
		return file;
	if (*path == '/')
		path++;

	if (*path == '\0')
	{
		file.first_cluster = fat32.root_cluster;
		file.is_dir = 1;
		return file;
	}

	cur_cluster = fat32.root_cluster;
	while (1)
	{
		comp_len = 0;
		while (path[comp_len] && path[comp_len] != '/' && comp_len < 255U)
		{
			comp[comp_len] = path[comp_len];
			comp_len++;
		}
		comp[comp_len] = '\0';
		if (path[comp_len] && path[comp_len] != '/')
			return file;

		if (comp_len == 0)
			return file;

		found = (FAT32_File){0};
		if (!fat32_search_dir(cur_cluster, comp, &found))
			return file;
		if (path[comp_len] == '\0')
			return found;
		if (!found.is_dir)
			return file;

		cur_cluster = found.first_cluster;
		path += comp_len + 1U;
	}
}

FAT32_File fat32_create(const char *path)
{
	FAT32_File	file;
	FAT32_File	found;
	uint32_t	cur_cluster;
	uint32_t	new_cluster;
	uint8_t		name83[11];
	char		comp[256];
	uint32_t	comp_len;
	const char	*remaining;

	file = (FAT32_File){0};
	if (!path || !fat32_ready())
		return file;
	if (*path == '/')
		path++;

	cur_cluster = fat32.root_cluster;
	remaining = path;

	while (1)
	{
		comp_len = 0;
		while (remaining[comp_len] && remaining[comp_len] != '/' && comp_len < 255U)
		{
			comp[comp_len] = remaining[comp_len];
			comp_len++;
		}
		comp[comp_len] = '\0';
		if (remaining[comp_len] && remaining[comp_len] != '/')
			return file;

		if (comp_len == 0)
			return file;

		if (remaining[comp_len] == '\0')
			break;

		found = (FAT32_File){0};
		if (!fat32_search_dir(cur_cluster, comp, &found) || !found.is_dir)
			return file;
		cur_cluster = found.first_cluster;
		remaining += comp_len + 1U;
	}

	if (fat32_name_to_83(comp, name83) < 0)
		return file;

	if (fat32_search_dir(cur_cluster, comp, &found))
		return file;

	if (fat32_find_free_cluster(&new_cluster) != 0)
		return file;
	if (new_cluster < 2 || new_cluster >= fat32_max_clusters())
		return file;

	bzero(g_cluster_buf, cluster_bytes());
	if (fat32_write_cluster(new_cluster, g_cluster_buf) != 0)
		return file;
	if (fat32_set_fat_entry(new_cluster, FAT32_EOC) != 0)
		return file;
	if (fat32_create_dir_entry(cur_cluster, name83, new_cluster, 0x20U) != 0)
		return file;

	file.first_cluster = new_cluster;
	file.size = 0;
	file.pos = 0;
	file.dir_cluster = cur_cluster;
	file.is_dir = 0;

	return fat32_open(path);
}

static int	fat32_is_directory_empty(uint32_t dir_cluster)
{
	uint32_t	cluster;
	uint32_t	entries;
	uint32_t	i;
	uint8_t		*entry;
	uint32_t	hops;
	uint32_t	max_clusters;

	cluster = dir_cluster;
	hops = 0;
	max_clusters = fat32_max_clusters();
	while (cluster)
	{
		if (max_clusters == 0 || hops++ >= max_clusters)
			return (0);
		if (fat32_read_cluster(cluster, g_cluster_buf) != 0)
			return (0);
		entries = cluster_bytes() / FAT32_DIR_ENTRY_SIZE;
		i = 0;
		while (i < entries)
		{
			entry = &g_cluster_buf[i * FAT32_DIR_ENTRY_SIZE];
			if (entry[DIR_NAME_OFF] == 0x00)
				return (1);
			if (entry[DIR_NAME_OFF] == 0xE5)
			{
				i++;
				continue;
			}
			if (entry[DIR_ATTR_OFF] == FAT32_ATTR_LFN)
			{
				i++;
				continue;
			}
			if (entry[DIR_ATTR_OFF] & 0x08U)
			{
				i++;
				continue;
			}
			return (0);
		}
		if (fat32_get_next_cluster(cluster, &cluster) != 0)
			return (0);
	}
	return (1);
}

FAT32_File	fat32_mkdir(const char *path)
{
	FAT32_File	dir;
	FAT32_File	found;
	uint32_t	cur_cluster;
	uint32_t	new_cluster;
	uint8_t		name83[11];
	char		comp[256];
	uint32_t	comp_len;
	const char	*remaining;

	dir = (FAT32_File){0};
	if (!path || !fat32_ready())
		return (dir);
	if (*path == '/')
		path++;
	cur_cluster = fat32.root_cluster;
	remaining = path;
	while (1)
	{
		comp_len = 0;
		while (remaining[comp_len] && remaining[comp_len] != '/' && comp_len < 255U)
		{
			comp[comp_len] = remaining[comp_len];
			comp_len++;
		}
		comp[comp_len] = '\0';
		if (remaining[comp_len] && remaining[comp_len] != '/')
			return (dir);
		if (comp_len == 0)
			return (dir);
		if (remaining[comp_len] == '\0')
			break;
		found = (FAT32_File){0};
		if (!fat32_search_dir(cur_cluster, comp, &found) || !found.is_dir)
			return (dir);
		cur_cluster = found.first_cluster;
		remaining += comp_len + 1U;
	}
	if (fat32_name_to_83(comp, name83) < 0)
		return (dir);
	if (fat32_search_dir(cur_cluster, comp, &found))
		return (dir);
	if (fat32_find_free_cluster(&new_cluster) != 0)
		return (dir);
	if (new_cluster < 2 || new_cluster >= fat32_max_clusters())
		return (dir);
	bzero(g_cluster_buf, cluster_bytes());
	if (fat32_write_cluster(new_cluster, g_cluster_buf) != 0)
		return (dir);
	if (fat32_set_fat_entry(new_cluster, FAT32_EOC) != 0)
		return (dir);
	if (fat32_create_dir_entry(cur_cluster, name83, new_cluster, FAT32_ATTR_DIRECTORY) != 0)
		return (dir);
	return (fat32_open(path));
}

int	fat32_rmdir(const char *path)
{
	FAT32_File	dir;

	dir = fat32_open(path);
	if (dir.first_cluster == 0 || !dir.is_dir)
		return (-1);
	if (dir.dir_cluster < 2)
		return (-1);
	if (!fat32_is_directory_empty(dir.first_cluster))
		return (-1);
	if (fat32_free_cluster_chain(dir.first_cluster) != 0)
		return (-1);
	if (fat32_delete_dir_entry(&dir) != 0)
		return (-1);
	return (0);
}


int	fat32_read(FAT32_File *file, uint8_t *buffer, uint32_t len)
{

	uint32_t	remaining;
	uint32_t	read_total;
	uint32_t	cluster;
	uint32_t	offset;
	uint32_t	cbytes;
	uint32_t	copy_len;
	uint32_t	skip_hops;
	uint32_t	read_hops;
	uint32_t	max_clusters;

	if (!file || !buffer || !fat32_ready())
		return -1;
	if (file->first_cluster < 2)
		return -1;
	if (file->pos >= file->size)
		return 0;

	remaining = file->size - file->pos;
	if (len < remaining)
		remaining = len;

	cluster = file->first_cluster;
	offset = file->pos;
	cbytes = cluster_bytes();
	skip_hops = 0;
	read_hops = 0;
	max_clusters = fat32_max_clusters();

	while (offset >= cbytes)
	{
		if (skip_hops++ >= max_clusters)
			return -1;

		if (fat32_get_next_cluster(cluster, &cluster) != 0)
			return -1;

		if (cluster == 0)
			return -1;

		offset -= cbytes;
	}

	read_total = 0;
	while (remaining > 0 && cluster)
	{
		if (read_hops++ >= max_clusters)
			return -1;

		if (fat32_read_cluster(cluster, g_cluster_buf) != 0)
			return -1;

		copy_len = cbytes - offset;
		if (copy_len > remaining)
			copy_len = remaining;

		memcpy(buffer + read_total, g_cluster_buf + offset, copy_len);

		read_total += copy_len;
		remaining -= copy_len;
		offset = 0;

		if (remaining > 0)
		{
			if (fat32_get_next_cluster(cluster, &cluster) != 0)
				return -1;
		}
	}

	file->pos += read_total;
	return (int)read_total;
}

int	fat32_truncate(FAT32_File *file)
{
	uint32_t	next;
	uint32_t	old_tail;

	if (!file || !fat32_ready())
		return -1;

	if (file->first_cluster < 2)
		return -1;
	if (fat32_get_next_cluster(file->first_cluster, &next) != 0)
		return -1;

	old_tail = next;
	if (fat32_set_fat_entry(file->first_cluster, FAT32_EOC) != 0)
		return -1;
	if (old_tail != 0)
	{
		if (fat32_free_cluster_chain(old_tail) != 0)
		{
			fat32_set_fat_entry(file->first_cluster, FAT32_EOC);
			return -1;
		}
	}

	bzero(g_cluster_buf, cluster_bytes());
	fat32_write_cluster(file->first_cluster, g_cluster_buf);

	file->size = 0;
	file->pos = 0;

	if (fat32_update_dir_entry(file) != 0)
		return -1;

	return 0;
}


int	fat32_write(FAT32_File *file, const uint8_t *buffer, uint32_t len)
{
	uint32_t	remaining;
	uint32_t	write_total;
	uint32_t	cluster;
	uint32_t	prev_cluster;
	uint32_t	offset;
	uint32_t	cbytes;
	uint32_t	copy_len;
	uint32_t	lba;
	uint32_t	hops;
	uint32_t	max_clusters;

	if (!file || !buffer || !fat32_ready())
		return -1;
	if (file->first_cluster < 2)
		return -1;
	if (len == 0)
		return 0;

	remaining = len;
	cluster = file->first_cluster;
	offset = file->pos;
	cbytes = cluster_bytes();
	hops = 0;
	max_clusters = fat32_max_clusters();

	while (offset >= cbytes)
	{
		if (max_clusters == 0 || hops++ >= max_clusters)
			return -1;
		prev_cluster = cluster;
		if (fat32_get_next_cluster(cluster, &cluster) != 0)
			return -1;
		if (cluster == 0)
		{
			if (fat32_allocate_cluster_after(prev_cluster, &cluster) != 0)
				return -1;
		}
		offset -= cbytes;
	}

	write_total = 0;
	while (remaining > 0 && cluster)
	{
		if (max_clusters == 0 || hops++ >= max_clusters)
			return -1;
		if (fat32_read_cluster(cluster, g_cluster_buf) != 0)
			return -1;

		copy_len = cbytes - offset;
		if (copy_len > remaining)
			copy_len = remaining;

		memcpy(g_cluster_buf + offset, buffer + write_total, copy_len);

		lba = fat32_cluster_to_lba(cluster);
		if (lba == 0)
			return -1;
		
		if (block_write_multi(lba, fat32.sectors_per_cluster, g_cluster_buf) != 0)
			return -1;

		// update cluster cache
		for (uint32_t ci = 0; ci < CLUSTER_CACHE_ENTRIES; ci++)
		{
			if (cluster_cache[ci].valid && cluster_cache[ci].cluster == cluster)
			{
				memcpy(cluster_cache[ci].data, g_cluster_buf, cbytes);
				cluster_cache[ci].dirty = 1;
				cluster_cache[ci].age = ++cluster_cache_clock;
				break;
			}
		}


		write_total += copy_len;
		remaining -= copy_len;
		offset = 0;

		if (remaining > 0)
		{
			prev_cluster = cluster;
			if (fat32_get_next_cluster(cluster, &cluster) != 0)
				return -1;
			if (cluster == 0)
			{
				if (fat32_allocate_cluster_after(prev_cluster, &cluster) != 0)
					return -1;
			}
		}
	}
	file->pos += write_total;
	if (file->pos > file->size)
	{
		file->size = file->pos;
		if (fat32_update_dir_entry(file) != 0)
			return -1;
	}

	return (int)write_total;
}

void	fat32_close(FAT32_File *file)
{
	if (!file)
		return;
	fat32_sync();

	if (file->first_cluster >= 2 && file->dir_cluster >= 2)
		fat32_update_dir_entry(file);

	fat32_sync();
	file->first_cluster = 0;
	file->size = 0;
	file->pos = 0;
	file->dir_cluster = 0;
	file->dir_index = 0;
}

void	fat32_list_dir(const char *path, void (*print)(const char *name, uint32_t size))
{
	uint32_t	cluster;
	uint32_t	entries;
	uint32_t	i;
	uint8_t		*entry;
	uint32_t	hops;
	uint32_t	max_clusters;
	char		name[13];
	char		lfn_buf[FAT32_LFN_MAX_LEN];
	int			lfn_valid;
	uint32_t	j;
	FAT32_File	dir;

	if (!print || !fat32_ready())
		return;

	if (!path || path[0] == '\0' || (path[0] == '/' && path[1] == '\0'))
		cluster = fat32.root_cluster;
	else
	{
		char new_path[1024];
		strlcpy(new_path, path, sizeof(new_path));
		for (int i = strlen(new_path) - 1; i > 0 && new_path[i] == '/'; i--)
			new_path[i] = '\0';
		dir = fat32_open(new_path);
		if (!dir.is_dir || dir.first_cluster < 2)
			return;
		cluster = dir.first_cluster;
	}
	hops = 0;
	max_clusters = fat32_max_clusters();
	bzero((uint8_t *)lfn_buf, FAT32_LFN_MAX_LEN);
	lfn_valid = 0;

	while (cluster)
	{
		if (max_clusters == 0 || hops++ >= max_clusters)
			return;
		if (fat32_read_cluster(cluster, g_cluster_buf) != 0)
			return;

		entries = cluster_bytes() / FAT32_DIR_ENTRY_SIZE;
		for (i = 0; i < entries; i++)
		{
			entry = &g_cluster_buf[i * FAT32_DIR_ENTRY_SIZE];

			if (entry[DIR_NAME_OFF] == 0x00)
				return;
			if (entry[DIR_NAME_OFF] == 0xE5)
			{
				lfn_valid = 0;
				continue;
			}

			if (entry[DIR_ATTR_OFF] == FAT32_ATTR_LFN)
			{
				uint8_t seq = entry[0];
				if (seq & FAT32_LFN_SEQ_LAST)
				{
					bzero((uint8_t *)lfn_buf, FAT32_LFN_MAX_LEN);
					lfn_valid = 1;
				}
				if (lfn_valid)
				{
					uint8_t seq_num = seq & 0x3FU;
					if (seq_num >= 1U && seq_num <= FAT32_LFN_MAX_ENTRIES)
						lfn_fill(entry, lfn_buf, seq_num);
				}
				continue;
			}
			if (entry[DIR_ATTR_OFF] & 0x08U)
			{
				lfn_valid = 0;
				continue;
			}

			if (lfn_valid && lfn_buf[0] != '\0')
			{
				print(lfn_buf, mem_read32(entry + DIR_FILESIZE_OFF));
			}
			else
			{
				j = 0;
				while (j < 8 && entry[j] != ' ')
				{
					name[j] = entry[j];
					j++;
				}
				if (entry[8] != ' ')
				{
					name[j++] = '.';
					name[j++] = entry[8];
					if (entry[9]  != ' ') name[j++] = entry[9];
					if (entry[10] != ' ') name[j++] = entry[10];
				}
				name[j] = '\0';
				print(name, mem_read32(entry + DIR_FILESIZE_OFF));
			}
			lfn_valid = 0;
		}

		if (fat32_get_next_cluster(cluster, &cluster) != 0)
			return;
	}
}

int	fat32_mount(int partition_id)
{
	uint32_t	part_lba;
	uint8_t		type;

	if (partition_id < 0 || partition_id >= 4)
		return -1;
	uint8_t	*mbr = fat_get_sector(0);
	if (mbr == 0)
	{
		log("Could not read MBR block 0\n", LOG_ERROR);
		return -1;
	}
	if (mbr[510] == 0x55 && mbr[511] == 0xAA)
	{
		part_lba = mem_read32(mbr + 446 + (16 * partition_id) + 8); // read lba of partition
		type = mbr[446 + (16 * partition_id) + 4];
		
		#if DEBUG == 0
		if (type != 0x0B && type != 0x0C)
		{
			log("Invalid partition type: %x, need to be FAT32\n", LOG_ERROR | LOG_INDENT, type);
			return -1;
		}
		#else
		(void)type;
		#endif
		if (part_lba != 0)
		{
			if (parse_bpb(part_lba) == 0)
			{
				fat32_sync();
				return 0;
			}
		}
	}
	if (!parse_bpb(0))
		fat32_sync();
	else
		return -1;
	return 0;
}

int filesystem_ready(void)
{
	return fat32_ready();
}
