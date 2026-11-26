#include <modbus.h>
#include <cstdio>

int main()
{
	modbus_t* ctx = modbus_new_tcp("127.0.0.1", 1502);
	if (ctx == nullptr)
	{
		std::perror("modbus_new_tcp");
		return 1;
	}
	
	modbus_free(ctx);
	return 0;
}
