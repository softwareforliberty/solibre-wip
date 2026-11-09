/*
 * Partitions: finding the main and boot partitions by GPT partition name
 * among those the kernel reports (R24). Pure logic.
 */
#ifndef CORE_PARTITIONS_H
#define CORE_PARTITIONS_H

#include <stddef.h>

#define PART_DEV_BYTES 32  // the kernel's device name, such as vda2
#define PART_NAME_BYTES 72 // a GPT partition name is at most 36 characters

/**
 * struct part - A partition with a GPT name.
 * @dev: The kernel's device name.
 * @name: The GPT partition name.
 */
struct part {
	char dev[PART_DEV_BYTES];
	char name[PART_NAME_BYTES];
};

enum part_result {
	PART_FOUND,
	PART_MISSING,
	PART_DUPLICATE,
};

/**
 * partitions_find() - Look for the partition with a GPT name.
 * @v: The partitions.
 * @n: How many.
 * @name: The GPT partition name.
 * @index: Receives the index in @v for PART_FOUND.
 *
 * Return: PART_FOUND, PART_MISSING, or PART_DUPLICATE when more than one
 * partition has the name.
 */
enum part_result partitions_find(const struct part *v, size_t n,
				 const char *name, size_t *index);

/**
 * partitions_list() - List the devices that have a GPT name.
 * @v: The partitions.
 * @n: How many.
 * @name: The GPT partition name.
 * @out: Receives the device names separated by ", ".
 * @size: Size of @out in bytes.
 *
 * Return: 0, or -ENAMETOOLONG when the list and its NUL don't fit.
 */
int partitions_list(const struct part *v, size_t n, const char *name, char *out,
		    size_t size);

/**
 * partitions_parse_uevent() - Read a block device's uevent file.
 * @text: The file's contents.
 * @p: Receives the DEVNAME= and PARTNAME= values.
 *
 * Return: 0, -ENOENT when either line is missing, so the caller skips the
 * device, or -ENAMETOOLONG when a value doesn't fit @p.
 */
int partitions_parse_uevent(const char *text, struct part *p);

#endif /* CORE_PARTITIONS_H */
