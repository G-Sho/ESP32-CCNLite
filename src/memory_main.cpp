#include <Arduino.h>

extern "C" void run_memory(void);

extern "C" void sample_memory(const char *table, const char *phase, int target,
                              int actual, int ok)
{
    const unsigned available = ESP.getFreeHeap();
    const unsigned minimum = ESP.getMinFreeHeap();
    const unsigned largest = ESP.getMaxAllocHeap();
#ifdef MEM_INTERFACES
    const char *variant = "memory_opt";
#else
    const char *variant = "memory";
#endif
    Serial.printf("%s,%s,%s,%d,%d,%d,%u,%u,%u\n", variant, table, phase,
                  target, actual, ok, available, minimum, largest);
}

void setup()
{
    Serial.begin(115200);
    delay(1000);
    Serial.println("variant,table,phase,target,actual,ok,free_B,min_B,largest_B");
    sample_memory("ALL", "boot", 0, 0, 1);
    run_memory();
}

void loop()
{
    delay(1000);
}
