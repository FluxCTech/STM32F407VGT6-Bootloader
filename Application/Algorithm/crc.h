#ifndef CRC_H
#define CRC_H

#include <stdint.h>

class Class_CRC
{
public:
	static uint16_t Modbus_CRC16(const uint8_t* Data, uint16_t Length);

};



#endif

