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


#ifndef _lkpi_iic_if_h_
#define _lkpi_iic_if_h_


struct i2c_adapter;

/** @brief Unique descriptor for the LKPI_IIC_ADD_ADAPTER() method */
extern struct kobjop_desc lkpi_iic_add_adapter_desc;
/** @brief A function implementing the LKPI_IIC_ADD_ADAPTER() method */
typedef int lkpi_iic_add_adapter_t(device_t dev, struct i2c_adapter *adapter);

static __inline int LKPI_IIC_ADD_ADAPTER(device_t dev,
                                         struct i2c_adapter *adapter)
{
	kobjop_t _m;
	int rc;
	KOBJOPLOOKUP(((kobj_t)dev)->ops,lkpi_iic_add_adapter);
	rc = ((lkpi_iic_add_adapter_t *) _m)(dev, adapter);
	return (rc);
}

/** @brief Unique descriptor for the LKPI_IIC_GET_ADAPTER() method */
extern struct kobjop_desc lkpi_iic_get_adapter_desc;
/** @brief A function implementing the LKPI_IIC_GET_ADAPTER() method */
typedef struct i2c_adapter * lkpi_iic_get_adapter_t(device_t dev);

static __inline struct i2c_adapter * LKPI_IIC_GET_ADAPTER(device_t dev)
{
	kobjop_t _m;
	struct i2c_adapter * rc;
	KOBJOPLOOKUP(((kobj_t)dev)->ops,lkpi_iic_get_adapter);
	rc = ((lkpi_iic_get_adapter_t *) _m)(dev);
	return (rc);
}

#endif /* _lkpi_iic_if_h_ */
