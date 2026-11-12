/* Memory map used by cortex-m-rt's linker script (link.x).
 *
 * FLASH: the H750 only has 128 KB of internal flash.
 * RAM:   we use DTCM (0x2000_0000, 128 KB). It is tightly coupled to the CPU,
 *        so it is fast and is NOT affected by the data cache.
 *
 * The C project's linker.ld uses exactly the same two regions, so code and
 * data live in the same kind of memory in both builds.
 */
MEMORY
{
  FLASH : ORIGIN = 0x08000000, LENGTH = 128K
  RAM   : ORIGIN = 0x20000000, LENGTH = 128K
}
