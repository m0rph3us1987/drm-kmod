/*
 * This file is @generated automatically.
 * Do not modify anything in here by hand.
 *
 * Created from source file
 *   /media/m0rph3us1987/DATA_EXT4/ps4/freebsd/ps4freebsd/sys/compat/linuxkpi/common/src/lkpi_iic_if.m
 * with
 *   makeobjops.awk
 *
 * See the source file for legal information
 */

#include <sys/param.h>
#include <sys/queue.h>
#include <sys/kernel.h>
#include <sys/kobj.h>
#include "lkpi_iic_if.h"

struct kobjop_desc lkpi_iic_add_adapter_desc = {
	0, { &lkpi_iic_add_adapter_desc, (kobjop_t)kobj_error_method }
};

struct kobjop_desc lkpi_iic_get_adapter_desc = {
	0, { &lkpi_iic_get_adapter_desc, (kobjop_t)kobj_error_method }
};

