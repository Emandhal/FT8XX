// Unit test with a fake EVE chip (FT810 to FT813, and FT800/FT801 with the SPI and the I2C host interfaces). Run it alone with 'python run_test.py' (this folder is self-contained), or on all the targets with Tests/Drivers/build_tests.py.
// The build lines below are read by both scripts (paths relative to this folder). The variant uses the dynamic interfaces, the NULL checks, the generic GPIO functions and all the touch controllers.
// TEST-SOURCES: ../FT8XX.c ../FT81X.c ../FT80X.c
// TEST-INCLUDES: ..
// TEST-VARIANTS: -DUSE_DYNAMIC_INTERFACE -DCHECK_NULL_PARAM -DUSE_GENERICS_DEFINED -DFT8XX_USE_ALL_TOUCH -DFT8XX_USE_FT80X -DFT8XX_CHECK_DL_OVERFLOW -DFT8XX_USE_WIDGETS
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "FT8XX.h"
#include "FT8XX_Displays.h"
#include "UnitTest.h"

//=============================================================================
// Fake EVE chip. The addresses and the values of this part come from the datasheet BRT_000002 and the programmer guide BRT_000031 (not from the driver headers)
//   - SPI: memory read = 3 bytes of address (22 bits) + 1 dummy byte (+1 with REG_SPI_WIDTH bit 2) + data, memory write = address with bit 23 set + data,
//     host command = 01cccccc, parameter, 00 (ACTIVE is 00 00 00: 01000000 does not wake a real chip, measured on a FT812). One transaction = the packets between two chip select releases
//   - RAM_CMD is a circular buffer of 4096 bytes (the writes wrap by themselves), REG_CMD_WRITE starts the co-processor that executes the commands up to this pointer
//   - the co-processor knows the commands of the programmer guide used by the driver; any other command or a bad length puts REG_CMD_READ to 0xFFF (error)
//   - the display list (between CMD_DLSTART and CMD_SWAP) holds 2048 commands (measured on a FT812); REG_CMD_DL is its size in bytes (saturated at 8191), the 2049th command puts REG_CMD_READ to 0xFFF
//   - images: the real chip decodes PNG/JPEG, this one uses a tiny format: width (16 bits), height (16 bits), payload size (32 bits), payload
//=============================================================================
#define MEM_SIZE        0x30A000u
#define A_RAM_G         0x000000u
#define A_CHIPID        0x0C0000u
#define A_REG_ID        0x302000u
#define A_REG_CLOCK     0x302008u
#define A_REG_FREQUENCY 0x30200Cu
#define A_REG_CPURESET  0x302020u
#define A_REG_INT_FLAGS 0x3020A8u
#define A_REG_CMD_READ  0x3020F8u
#define A_REG_CMD_WRITE 0x3020FCu
#define A_REG_CMD_DL    0x302100u
#define A_REG_TRIM      0x302180u
#define A_REG_SPI_WIDTH 0x302188u
#define A_REG_TOUCH_XY  0x30218Cu
#define A_REG_FIFO_RD   0x309014u
#define A_REG_FIFO_WR   0x309018u
#define A_RAM_CMD       0x308000u

static uint8_t Mem[MEM_SIZE];
static uint8_t Frame[8300]; static size_t FrameLen, FrameStored;     // Bytes of the transaction in progress, and bytes of it already stored in the memory (the chip stores them as they arrive)

static uint32_t Rd32(uint32_t a) { return (uint32_t)Mem[a] | ((uint32_t)Mem[a + 1] << 8) | ((uint32_t)Mem[a + 2] << 16) | ((uint32_t)Mem[a + 3] << 24); }
static void Wr32(uint32_t a, uint32_t v) { Mem[a] = (uint8_t)v; Mem[a + 1] = (uint8_t)(v >> 8); Mem[a + 2] = (uint8_t)(v >> 16); Mem[a + 3] = (uint8_t)(v >> 24); }
static uint32_t CmdWordAt(uint32_t off) { return Rd32(A_RAM_CMD + (off & 4095u)); }
static bool IsRegArea(uint32_t a) { return ((a >= 0x302000u) && (a < 0x303000u)) || ((a >= 0x309000u) && (a < 0x30A000u)); }

// --- state of the fake and logs
static int Chip;                                                       // 0 = FT810 .. 3 = FT813
static bool IntOsc;                                                    // The PLL uses the internal oscillator
static uint32_t TrimBaseHz, TrimStepHz;                                // Frequency of the internal oscillator = TrimBaseHz + TrimStepHz * REG_TRIM
static uint32_t TrimZeroHz;                                            // If not 0: frequency with REG_TRIM = 0 (the factory setting, out of the line of the values 1 to 31)
static uint32_t SpiByteUs;                                             // Time of one byte on the SPI (us), 0 = the transfers take no time
static uint64_t NowUs;                                                 // Time of the fake (µs)
static int BootReads, CpuResetReads;                                   // Count of REG_ID reads that return 0, of REG_CPURESET reads that return 7
static uint8_t Blob[0x40000]; static uint32_t BlobExpect, BlobLen, BlobLeft, BlobDst; static int BlobBadPad;  // Data of CMD_INFLATE or CMD_PLAYVIDEO: expected size, received
static uint64_t LogoUntil; static int LogoAccess; static bool CalibStall; static uint32_t CalibResult, SnapPclk; // CMD_LOGO, CMD_CALIBRATE, CMD_SNAPSHOT
static bool VidActive, VidPlaying; static uint32_t VidFaultAt, VidHeaderBytes, VidFrameBytes, VidFramesLeft, CopResets;  // Video from the media FIFO
static uint32_t MwAddr, MwLeft, InflateEnd; static int MwBadPad;      // CMD_MEMWRITE in progress, result of CMD_GETPTR
static bool CopStall, CopFail;                                         // The co-processor does not consume the commands / goes in error at the next execution
static int SpiFailAt, SpiCalls, BadFrames, BadCS, DmaChecks, DmaTxn, DmaResult; // SPI error injection and checks
static uint8_t UsedCS = 3;
static bool DmaMode;                                                   // The interface has a DMA: a non-blocking transfer is kept and made when a check answers 'finished' (else it is made at once)
static bool DmaPending; static int DmaIntrusions, DmaStarts, DmaStartError, DmaNumber; // Transfer in progress, transfers on the bus while it is in progress, transfers started, error of the next start, last number given
static bool UseI2C;                                                    // The device under test uses the I2C host interface (FT800/FT801 only)
static void *ExpectedSPI; static int BadPtr;            // The interface functions shall receive their own interface descriptor (BadPtr counts the mistakes, never reset)
#ifdef FT8XX_I2C_DEFINED
static void *ExpectedI2C; static uint8_t UsedI2C = 0x4A;               // I2C address of the fake (8-bit form): FT8XX_I2C_ADDRESS(1, 0, 1)
#endif
static int I2cInitCalls, I2cOpen, I2cReadPending; static uint32_t I2cInitFreq; // I2C: calls of the initialization, transaction in progress (a write that was not stopped), address of a read sent
static struct { uint8_t b0, b1; } Host[64]; static int HostCount;
static struct { uint32_t addr; int n; uint32_t val; uint64_t t; uint32_t raw; } WLog[512]; static int WCount;
static struct { uint32_t addr; int n; uint32_t raw; } RLog[512]; static int RCount;
static uint32_t TouchScript[16]; static int TouchCount, TouchPos;      // Values returned by REG_TOUCH_DIRECT_XY (the last one is repeated)
static uint32_t FifoBase, FifoSize;                                    // Media FIFO of CMD_MEDIAFIFO
static struct { uint32_t addr; uint16_t w, h; } LastImg;               // Last image decoded
static uint32_t LastLoadOptions; static int LoadCount;
static uint32_t DlLog[2048]; static int DlCount;                       // Display list words received (not the co-processor commands)
static struct { uint32_t cmd; uint32_t a[4]; char text[256]; int words; } CopLog[512]; static int CopCount;
static bool Family80, Clk36; static int BadDL, BadHost; static uint32_t HostAtW[64]; // FT800/FT801 chip: other addresses, host commands and display list commands (bad uses are counted)
static bool InDL; static uint32_t DlUsed;                              // Display list under construction (between CMD_DLSTART and CMD_SWAP) and its count of commands
static int StallReads;                                                 // The co-processor restarts after this count of REG_CMD_READ reads (0 = never by itself)
static bool FifoDrain;                                                 // Each read of REG_MEDIAFIFO_READ consumes all the data of the FIFO
static bool AnyCmd; static uint32_t RawWords[2048]; static int RawCount; // The co-processor accepts any word (configuration code of AN336) and keeps them
#define RawStart 0
static int AckAfterReads, AckReads; static uint32_t AckValue;           // REG_EHOST_TOUCH_ACK follows REG_EHOST_TOUCH_ID after this count of reads
#ifdef FT8XX_USE_GOODIX_TOUCH
static struct { eGPIO_State st; uint64_t t; } GoodixLog[16]; static int GoodixCount;
#endif

static void ChipReset(void)
{
#ifdef FT8XX_USE_GOODIX_TOUCH
  GoodixCount = 0;
#endif
  memset(Mem, 0, sizeof Mem);
  Family80 = (Chip >= 4); Clk36 = false; BadDL = BadHost = 0; Mem[A_CHIPID] = 0x08; Mem[A_CHIPID + 1] = (uint8_t)(Family80 ? (Chip - 4) : (0x10 + Chip)); Mem[A_CHIPID + 2] = 0x01; Mem[A_CHIPID + 3] = 0x00;
  InDL = false; DlUsed = 0;
  Mem[A_REG_ID] = 0x7C; Wr32(A_REG_CPURESET, 0); Wr32(A_REG_CMD_READ, 0); Wr32(A_REG_CMD_WRITE, 0);
  IntOsc = true; TrimBaseHz = 55000000u; TrimStepHz = 350000u; TrimZeroHz = 0; SpiByteUs = 0; NowUs = 0; BootReads = 0; CpuResetReads = 0; CopStall = CopFail = false;
  SpiFailAt = 0; SpiCalls = BadFrames = BadCS = DmaChecks = DmaTxn = 0; I2cInitCalls = I2cOpen = I2cReadPending = 0; I2cInitFreq = 0; DmaResult = ERR_NONE; FrameLen = FrameStored = 0; HostCount = WCount = RCount = 0;
  TouchCount = TouchPos = 0; StallReads = 0; FifoDrain = false; AnyCmd = false; RawCount = 0; DmaMode = DmaPending = false; DmaIntrusions = DmaStarts = DmaStartError = DmaNumber = 0; AckAfterReads = 0; AckReads = 0; AckValue = 0; FifoBase = 0; FifoSize = 0; memset(&LastImg, 0, sizeof LastImg); MwAddr = MwLeft = InflateEnd = 0; MwBadPad = 0; BlobExpect = BlobLen = BlobLeft = BlobDst = 0; BlobBadPad = 0; LogoUntil = 0; LogoAccess = 0; CalibStall = false; CalibResult = 1; SnapPclk = 0xFF; VidActive = VidPlaying = false; VidFaultAt = 0; VidHeaderBytes = 16; VidFrameBytes = 100; VidFramesLeft = 0; CopResets = 0; LastLoadOptions = 0; LoadCount = 0; DlCount = 0; CopCount = 0;
}
static uint32_t FreqHz(void) { return IntOsc ? (((TrimZeroHz != 0) && ((Mem[A_REG_TRIM] & 0x1F) == 0)) ? TrimZeroHz : (TrimBaseHz + TrimStepHz * (uint32_t)(Mem[A_REG_TRIM] & 0x1F))) : (Family80 ? (Clk36 ? 36000000u : 48000000u) : 60000000u); }
static uint32_t Crc32(const uint8_t* p, uint32_t n) { uint32_t c = 0xFFFFFFFFu; while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : (c >> 1); } return ~c; }

static const uint16_t F80Map[][2] = {                                                         // { offset in the FT80X from 0x102400, offset of the same register in the memory of the fake (FT81x layout, from 0x302000) }
  { 0x000, 0x000 },
  { 0x004, 0x004 },
  { 0x008, 0x008 },
  { 0x00C, 0x00C },
  { 0x010, 0x010 },
  { 0x014, 0x014 },
  { 0x018, 0x018 },
  { 0x01C, 0x020 },
  { 0x020, 0x024 },
  { 0x024, 0x028 },
  { 0x028, 0x02C },
  { 0x02C, 0x030 },
  { 0x030, 0x034 },
  { 0x034, 0x038 },
  { 0x038, 0x03C },
  { 0x03C, 0x040 },
  { 0x040, 0x044 },
  { 0x044, 0x048 },
  { 0x048, 0x04C },
  { 0x04C, 0x050 },
  { 0x050, 0x054 },
  { 0x054, 0x058 },
  { 0x058, 0x05C },
  { 0x05C, 0x060 },
  { 0x060, 0x064 },
  { 0x064, 0x068 },
  { 0x068, 0x06C },
  { 0x06C, 0x070 },
  { 0x070, 0x074 },
  { 0x074, 0x078 },
  { 0x078, 0x07C },
  { 0x07C, 0x080 },
  { 0x080, 0x084 },
  { 0x084, 0x088 },
  { 0x088, 0x08C },
  { 0x08C, 0x090 },
  { 0x090, 0x094 },
  { 0x098, 0x0A8 },
  { 0x09C, 0x0AC },
  { 0x0A0, 0x0B0 },
  { 0x0A4, 0x0B4 },
  { 0x0A8, 0x0B8 },
  { 0x0AC, 0x0BC },
  { 0x0B0, 0x0C0 },
  { 0x0B4, 0x0C4 },
  { 0x0B8, 0x0C8 },
  { 0x0BC, 0x0CC },
  { 0x0C0, 0x0D0 },
  { 0x0C4, 0x0D4 },
  { 0x0C8, 0x0D8 },
  { 0x0CC, 0x0DC },
  { 0x0E4, 0x0F8 },
  { 0x0E8, 0x0FC },
  { 0x0EC, 0x100 },
  { 0x0F0, 0x104 },
  { 0x0F4, 0x108 },
  { 0x0F8, 0x10C },
  { 0x0FC, 0x110 },
  { 0x100, 0x114 },
  { 0x104, 0x118 },
  { 0x108, 0x11C },
  { 0x10C, 0x120 },
  { 0x110, 0x124 },
  { 0x114, 0x128 },
  { 0x118, 0x12C },
  { 0x11C, 0x150 },
  { 0x120, 0x154 },
  { 0x124, 0x158 },
  { 0x128, 0x15C },
  { 0x12C, 0x160 },
  { 0x130, 0x164 },
  { 0x138, 0x16C },
  { 0x16C, 0x180 },
  { 0x174, 0x18C },
  { 0x178, 0x190 }
};
static uint32_t Canon(uint32_t raw)                                                                // Address of the FT800/FT801 -> address in the memory of the fake, 0xFFFFFFFF if it does not exist
{
  if (!Family80) return raw;
  if (raw < 0x100000u) return raw;
  if (raw >= 0x100000u && raw < 0x102000u) return raw + 0x200000u;                                  // RAM_DL
  if (raw >= 0x108000u && raw < 0x109000u) return raw + 0x200000u;                                  // RAM_CMD
  if (raw == 0x109000u) return 0x309000u;                                                           // REG_TRACKER
  if (raw >= 0x102400u && raw < 0x102580u)
  {
    const uint32_t off = (raw - 0x102400u) & ~3u;
    for (size_t i = 0; i < sizeof F80Map / sizeof F80Map[0]; i++) if (F80Map[i][0] == off) return 0x302000u + F80Map[i][1] + ((raw - 0x102400u) & 3u);
  }
  return 0xFFFFFFFFu;
}

// --- co-processor
static void AddCop(uint32_t cmd, const uint32_t* a, int na, int words) { if (CopCount < 512) { CopLog[CopCount].cmd = cmd; for (int i = 0; i < 4; i++) CopLog[CopCount].a[i] = (i < na) ? a[i] : 0; CopLog[CopCount].text[0] = 0; CopLog[CopCount].words = words; ++CopCount; } }
static int ArgCount(uint32_t c)
{
  switch (c)
  {
    case 0x00: case 0x01: case 0x26: case 0x2A: case 0x32: return 0;                                // DLSTART, SWAP, LOADIDENTITY, SETMATRIX, COLDSTART
    case 0x17: case 0x2F: case 0x31: return 0;                                                      // STOP, SCREENSAVER, LOGO
    case 0x15: case 0x38: case 0x3C: case 0x1F: return 1;                                           // CALIBRATE, SETBASE, SETSCRATCH, SNAPSHOT
    case 0x2B: return 2;                                                                            // SETFONT
    case 0x3B: case 0x43: return 3;                                                                 // SETFONT2, SETBITMAP
    case 0x30: case 0x35: return 4;                                                                 // SKETCH, CSKETCH
    case 0x33: return 6;                                                                            // GETMATRIX
    case 0x02: case 0x29: case 0x36: return 1;                                                      // INTERRUPT, ROTATE, SETROTATE
    case 0x19: return 2;                                                                            // REGREAD (ptr, result)
    case 0x23: return 1;                                                                            // GETPTR (result)
    case 0x1C: case 0x1E: case 0x27: case 0x28: case 0x24: case 0x39: case 0x3F: return 2;         // MEMZERO, APPEND, TRANSLATE, SCALE, LOADIMAGE (header), MEDIAFIFO, ROMFONT
    case 0x18: case 0x1B: case 0x1D: case 0x25: case 0x2C: return 3;                               // MEMCRC, MEMSET, MEMCPY, GETPROPS, TRACK (x,y / w,h / tag)
    case 0x09: case 0x0A: case 0x34: return 1;                                                      // BGCOLOR, FGCOLOR, GRADCOLOR
    case 0x16: return 2;                                                                            // SPINNER
    case 0x2D: case 0x2E: return 3;                                                                 // DIAL, NUMBER
    case 0x0B: case 0x0F: case 0x10: case 0x11: case 0x13: case 0x14: case 0x37: return 4;         // GRADIENT, PROGRESS, SLIDER, SCROLLBAR, GAUGE, CLOCK, SNAPSHOT2
    default: return -1;
  }
}
static uint32_t RegReadWord(uint32_t a);
static void StoreByte(uint32_t a, uint8_t v);
static uint32_t FifoHave(void) { return (FifoSize == 0) ? 0 : (Rd32(A_REG_FIFO_WR) + FifoSize - Rd32(A_REG_FIFO_RD)) % FifoSize; }
static void FifoTake(uint8_t* out, uint32_t n)                                                      // Reads n bytes of the media FIFO (they are there)
{
  const uint32_t rp = Rd32(A_REG_FIFO_RD);
  for (uint32_t i = 0; i < n; i++) out[i] = Mem[FifoBase + (rp + i) % FifoSize];
  Wr32(A_REG_FIFO_RD, (rp + n) % FifoSize);
}
static void RunCop(void)
{
  uint32_t rd = Rd32(A_REG_CMD_READ), wr = Rd32(A_REG_CMD_WRITE) & 0xFFFu;
  if (CopFail) { Wr32(A_REG_CMD_READ, 0xFFFu); CopFail = false; return; }
  if (rd == 0xFFFu) return;
  if (CopStall) return;
  if (AnyCmd) { for (uint32_t i = rd; i != wr; i = (i + 4) & 4095u) if (RawCount < 2048) RawWords[RawCount++] = CmdWordAt(i); Wr32(A_REG_CMD_READ, wr); return; }
  for (;;)
  {
    const uint32_t avail = ((wr - rd) & 4095u) / 4u;
    if (VidPlaying)                                                                                 // A video of the media FIFO: its command is already freed, the next ones wait for its end
    {
      uint32_t n = FifoHave();
      if (n > BlobExpect - BlobLen) n = BlobExpect - BlobLen;
      if (n > 0) { FifoTake(&Blob[BlobLen], n); BlobLen += n; }
      if ((VidFaultAt != 0) && (BlobLen >= VidFaultAt)) { VidActive = VidPlaying = false; Wr32(A_REG_CMD_READ, 0xFFFu); return; }
      if (BlobLen < BlobExpect) break;
      VidActive = VidPlaying = false;
    }
    if (avail == 0) break;
    const uint32_t w = CmdWordAt(rd);
    if (BlobLeft > 0)                                                                               // Data of CMD_INFLATE or CMD_PLAYVIDEO in the command buffer
    {
      const uint32_t n = (BlobLeft > 4) ? 4 : BlobLeft;
      if ((BlobDst != 0xFFFFFFFFu) && (BlobLen == 0) && ((w & 0xFF) != 0x78)) { BlobLeft = 0; Wr32(A_REG_CMD_READ, 0xFFFu); return; } // Not a zlib stream
      for (uint32_t i = 0; i < n; i++) Blob[BlobLen++] = (uint8_t)(w >> (8 * i));
      if ((n < 4) && ((w >> (8 * n)) != 0)) ++BlobBadPad;
      BlobLeft -= n; rd = (rd + 4) & 4095u;
      if ((BlobLeft == 0) && (BlobDst != 0xFFFFFFFFu)) { memcpy(&Mem[BlobDst], Blob, BlobLen); InflateEnd = BlobDst + BlobLen; } // The "decompression" of the fake copies the stream
      continue;
    }
    if (w == 0xFFFFFF22u)                                                                           // INFLATE(ptr) + data
    {
      if (avail < 2) break;
      uint32_t a[1] = { CmdWordAt(rd + 4) };
      AddCop(0x22, a, 1, 2); BlobDst = a[0]; BlobLen = 0; BlobLeft = BlobExpect; rd = (rd + 8) & 4095u; continue;
    }
    if (w == 0xFFFFFF3Au)                                                                           // PLAYVIDEO(options) + data, or the data from the media FIFO
    {
      if (Family80) { Wr32(A_REG_CMD_READ, 0xFFFu); return; }
      if (avail < 2) break;
      uint32_t a[1] = { CmdWordAt(rd + 4) };
      if ((a[0] & 16u) == 0) { AddCop(0x3A, a, 1, 2); BlobDst = 0xFFFFFFFFu; BlobLen = 0; BlobLeft = BlobExpect; rd = (rd + 8) & 4095u; continue; }
      VidActive = VidPlaying = true; BlobLen = 0; AddCop(0x3A, a, 1, 2); rd = (rd + 8) & 4095u; continue;
    }
    if (w == 0xFFFFFF40u)                                                                           // VIDEOSTART: reads the header from the media FIFO
    {
      if (Family80) { Wr32(A_REG_CMD_READ, 0xFFFu); return; }
      if (FifoHave() < VidHeaderBytes) { VidActive = true; Wr32(A_REG_CMD_READ, rd); return; }
      uint8_t h[64]; FifoTake(h, VidHeaderBytes); VidActive = false; AddCop(0x40, NULL, 0, 1); rd = (rd + 4) & 4095u; continue;
    }
    if (w == 0xFFFFFF41u)                                                                           // VIDEOFRAME(dst, ptr)
    {
      if (avail < 3) break;
      uint32_t a[2] = { CmdWordAt(rd + 4), CmdWordAt(rd + 8) };
      if (FifoHave() < VidFrameBytes) { VidActive = true; Wr32(A_REG_CMD_READ, rd); return; }
      FifoTake(&Mem[a[0]], VidFrameBytes); if (VidFramesLeft > 0) --VidFramesLeft;
      Wr32(a[1], VidFramesLeft * 0x500u); VidActive = false;                                        // Like a FT812: not 1 but a count, 0 at the end
      AddCop(0x41, a, 2, 3); rd = (rd + 12) & 4095u; continue;
    }
    if (MwLeft > 0)                                                                                 // Data of a CMD_MEMWRITE, written as it arrives
    {
      const uint32_t n = (MwLeft > 4) ? 4 : MwLeft;
      for (uint32_t i = 0; i < n; i++) StoreByte(MwAddr + i, (uint8_t)(w >> (8 * i)));
      if ((n < 4) && ((w >> (8 * n)) != 0)) ++MwBadPad;
      MwAddr += n; MwLeft -= n; rd = (rd + 4) & 4095u; continue;
    }
    if (w == 0xFFFFFF1Au)                                                                           // MEMWRITE(ptr, num) + data
    {
      if (avail < 3) break;
      uint32_t a[2] = { CmdWordAt(rd + 4), CmdWordAt(rd + 8) };
      MwAddr = Canon(a[0]); MwLeft = a[1];
      if (MwAddr == 0xFFFFFFFFu) { MwLeft = 0; Wr32(A_REG_CMD_READ, 0xFFFu); return; }
      AddCop(0x1A, a, 2, (int)(3 + (a[1] + 3) / 4)); rd = (rd + 12) & 4095u; continue;
    }
    if ((w & 0xFFFFFF00u) != 0xFFFFFF00u)                                                           // Display list command
    {
      if (Family80) { const uint32_t op = w >> 24; if (op == 0x27 || op == 0x28 || op == 0x29 || op == 0x2A || op == 0x2B || op == 0x2C) ++BadDL; } // BITMAP_LAYOUT_H, BITMAP_SIZE_H, VERTEX_FORMAT, PALETTE_SOURCE, VERTEX_TRANSLATE do not exist on the FT80X
      if (DlCount < 2048) DlLog[DlCount++] = w;
      if (InDL)
      {
        if (++DlUsed > 2048u) { InDL = false; DlUsed = 0; Wr32(A_REG_CMD_DL, 8191u); Wr32(A_REG_CMD_READ, 0xFFFu); return; }   // The display list overflows: co-processor error
        Wr32(A_REG_CMD_DL, (DlUsed * 4u > 8191u) ? 8191u : DlUsed * 4u);
      }
      rd = (rd + 4) & 4095u; continue;
    }
    const uint32_t c = w & 0xFFu;
    const int tn = (c == 0x0C) ? 2 : ((c == 0x0D) || (c == 0x0E) || (c == 0x12)) ? 3 : 0;          // TEXT, BUTTON, KEYS, TOGGLE: fixed words, then a string with NUL padded to 4 bytes
    if (tn > 0)
    {
      if (avail < (uint32_t)(tn + 1)) break;
      uint32_t k = 0; bool found = false; char text[256]; memset(text, 0, sizeof text);
      for (uint32_t i = 0; (i / 4 + 1 + (uint32_t)tn) < avail && i < 255; i++) { const uint8_t b = (uint8_t)(CmdWordAt(rd + 4 + 4 * (uint32_t)tn + (i & ~3u)) >> (8 * (i & 3u))); if (b == 0) { k = i; found = true; break; } text[i] = (char)b; }
      if (!found) break;
      const uint32_t words = (k + 1 + 3) / 4;
      uint32_t a[3] = { CmdWordAt(rd + 4), CmdWordAt(rd + 8), (tn > 2) ? CmdWordAt(rd + 12) : 0 };
      AddCop(c, a, tn, (int)(1 + (uint32_t)tn + words)); strcpy(CopLog[CopCount - 1].text, text);
      rd = (rd + 4 + 4 * (uint32_t)tn + words * 4) & 4095u; continue;
    }
    const int na = ArgCount(c);
    if (Family80 && (c == 0x36 || c == 0x38 || c == 0x39 || c == 0x3B || c == 0x3C || c == 0x3F || c == 0x43)) { Wr32(A_REG_CMD_READ, 0xFFFu); return; }  // CMD_SETROTATE, CMD_MEDIAFIFO and CMD_ROMFONT do not exist on the FT80X
    if (na < 0) { Wr32(A_REG_CMD_READ, 0xFFFu); return; }                                           // Unknown command: co-processor error
    if ((int)avail < 1 + na) break;
    uint32_t a[6] = { 0, 0, 0, 0, 0, 0 }; for (int i = 0; i < na; i++) a[i] = CmdWordAt(rd + 4 + 4 * (uint32_t)i);
    uint32_t used = 1 + (uint32_t)na;
    switch (c)
    {
      case 0x18: { Wr32(A_RAM_CMD + ((rd + 12) & 4095u), Crc32(&Mem[A_RAM_G + a[0]], a[1])); break; }       // MEMCRC: the result is the 3rd parameter
      case 0x1C: memset(&Mem[A_RAM_G + a[0]], 0, a[1]); break;                                              // MEMZERO(ptr, num)
      case 0x1B: memset(&Mem[A_RAM_G + a[0]], (int)(a[1] & 0xFF), a[2]); break;                             // MEMSET(ptr, value, num)
      case 0x1D: memmove(&Mem[A_RAM_G + a[0]], &Mem[A_RAM_G + a[1]], a[2]); break;                          // MEMCPY(dest, src, num)
      case 0x25: { Wr32(A_RAM_CMD + ((rd + 4) & 4095u), LastImg.addr + (uint32_t)LastImg.w * LastImg.h * 2u); Wr32(A_RAM_CMD + ((rd + 8) & 4095u), LastImg.w); Wr32(A_RAM_CMD + ((rd + 12) & 4095u), LastImg.h); break; }   // GETPROPS
      case 0x15: if (CalibStall) { Wr32(A_REG_CMD_READ, rd); return; } Wr32(A_RAM_CMD + ((rd + 4) & 4095u), CalibResult); break;   // CALIBRATE
      case 0x33: for (uint32_t i = 0; i < 6; i++) Wr32(A_RAM_CMD + ((rd + 4 + 4 * i) & 4095u), (i == 2) ? 0xFFFFFF00u : 0x100u * (i + 1)); break; // GETMATRIX
      case 0x1F: SnapPclk = Mem[0x302070]; Wr32(a[0], 0xCAFE1234u); break;                                    // SNAPSHOT: the pixel clock during the copy
      case 0x32: FifoSize = 0; break;                                                                         // COLDSTART forgets the media FIFO
      case 0x31: AddCop(c, a, 0, 1); Wr32(A_REG_CMD_READ, 0); Wr32(A_REG_CMD_WRITE, 0); FifoSize = 0; LogoUntil = NowUs + 2500000u; return; // LOGO resets the pointers
      case 0x19:                                                                                            // REGREAD: the result is the 2nd parameter
      {
        const uint32_t r = Canon(a[0]); if (r == 0xFFFFFFFFu) { Wr32(A_REG_CMD_READ, 0xFFFu); return; }
        Wr32(A_RAM_CMD + ((rd + 8) & 4095u), IsRegArea(r) ? RegReadWord(r) : Rd32(r)); break;
      }
      case 0x23: Wr32(A_RAM_CMD + ((rd + 4) & 4095u), InflateEnd); break;                                    // GETPTR
      case 0x39: FifoBase = a[0]; FifoSize = a[1]; Wr32(A_REG_FIFO_RD, 0); Wr32(A_REG_FIFO_WR, 0); break;   // MEDIAFIFO(ptr, size)
      case 0x00: InDL = true; DlUsed = 0; Wr32(A_REG_CMD_DL, 0); break;                                      // DLSTART
      case 0x01: InDL = false; DlUsed = 0; Wr32(A_REG_CMD_DL, 0); break;                                     // SWAP
      case 0x36: Wr32(0x302058u, a[0] & 7u); break;                                                         // SETROTATE
      case 0x24:                                                                                            // LOADIMAGE(ptr, options) + data
      {
        uint8_t hdr[8]; uint32_t L, total; bool fifo = (a[1] & 16u) != 0;
        if (fifo)
        {
          const uint32_t rp = Rd32(A_REG_FIFO_RD), wp = Rd32(A_REG_FIFO_WR); const uint32_t have = (wp - rp + FifoSize) % FifoSize;
          if (FifoSize == 0 || have < 8) goto stall;
          for (int i = 0; i < 8; i++) hdr[i] = Mem[FifoBase + (rp + (uint32_t)i) % FifoSize];
          L = (uint32_t)hdr[4] | ((uint32_t)hdr[5] << 8) | ((uint32_t)hdr[6] << 16) | ((uint32_t)hdr[7] << 24); total = (8 + L + 3) & ~3u;
          if (have < total) goto stall;
          LastImg.addr = a[0]; LastImg.w = (uint16_t)(hdr[0] | (hdr[1] << 8)); LastImg.h = (uint16_t)(hdr[2] | (hdr[3] << 8));
          for (uint32_t i = 0; i < L; i++) Mem[A_RAM_G + a[0] + i] = Mem[FifoBase + (rp + 8 + i) % FifoSize];
          Wr32(A_REG_FIFO_RD, (rp + total) % FifoSize);
        }
        else
        {
          if (avail < 1 + 2 + 2) goto stall;
          const uint32_t h0 = CmdWordAt(rd + 12), h1 = CmdWordAt(rd + 16);
          L = h1; total = (8 + L + 3) & ~3u;
          if (avail < 3 + total / 4) goto stall;
          LastImg.addr = a[0]; LastImg.w = (uint16_t)(h0 & 0xFFFF); LastImg.h = (uint16_t)(h0 >> 16);
          for (uint32_t i = 0; i < L; i++) Mem[A_RAM_G + a[0] + i] = (uint8_t)(CmdWordAt(rd + 20 + (i & ~3u)) >> (8 * (i & 3u)));
          used = 3 + total / 4;
        }
        LastLoadOptions = a[1]; ++LoadCount; break;
        stall: Wr32(A_REG_CMD_READ, rd); return;
      }
      default: break;
    }
    AddCop(c, a, na, (int)used);
    rd = (rd + used * 4) & 4095u;
  }
  Wr32(A_REG_CMD_READ, rd);
}

// --- registers
static uint32_t RegReadWord(uint32_t a)
{
  switch (a)
  {
    case A_REG_CMD_READ: if (StallReads > 0 && --StallReads == 0) { CopStall = false; RunCop(); } if (VidActive) RunCop(); return Rd32(a);
    case A_REG_FIFO_RD: if (FifoDrain) Wr32(a, Rd32(A_REG_FIFO_WR)); if (VidActive) RunCop(); return Rd32(a);
    case 0x30216Cu: if (!Family80) return Rd32(a);                                                       // On the FT80X this register is the host touch ACK too (same physical register)
    // fall through
    case 0x302170u: if (AckReads > 0) { --AckReads; return Rd32(a); } Wr32(a, AckValue); return AckValue;
    case A_REG_ID: if (BootReads > 0) { --BootReads; return 0; } return 0x7C;
    case A_REG_CPURESET: if (CpuResetReads > 0) { --CpuResetReads; return 7; } return Rd32(a);
    case A_REG_CLOCK: return (uint32_t)((NowUs * (uint64_t)FreqHz()) / 1000000u);
    case A_REG_INT_FLAGS: { const uint32_t v = Rd32(a); Wr32(a, 0); return v; }
    case A_REG_TOUCH_XY: { const uint32_t v = (TouchCount > 0) ? TouchScript[(TouchPos < TouchCount) ? TouchPos : TouchCount - 1] : 0x80000000u; ++TouchPos; return v; }
    default: return Rd32(a);
  }
}
static void StoreByte(uint32_t a, uint8_t v)
{
  if ((a >= A_RAM_CMD) && (a < A_RAM_CMD + 4096u)) a = A_RAM_CMD + (a - A_RAM_CMD);
  if (a == A_REG_TRIM) v &= 0x1F;                                                                   // REG_TRIM is 5 bits
  if (a < MEM_SIZE) Mem[a] = v;
}
static void HostCommand(uint8_t b0, uint8_t b1)
{
  if (HostCount < 64) { Host[HostCount].b0 = b0; Host[HostCount].b1 = b1; ++HostCount; }
  const uint8_t cmd = b0 & 0x3F; HostAtW[HostCount - 1 < 64 ? HostCount - 1 : 63] = (uint32_t)WCount;
  if (Family80 && (cmd == 0x30 || cmd == 0x31 || cmd == 0x09 || cmd == 0x03 || cmd == 0x08)) ++BadHost;   // PINDRIVE, PIN_PD_STATE, PD_ROMS, PWRDOWN 0x43 and CLKINT do not exist on the FT80X
  if (Family80 && cmd == 0x21) Clk36 = true;                                                              // CLK36M
  if (Family80 && cmd == 0x22) Clk36 = false;                                                             // CLK48M
  if (cmd == 0x04) IntOsc = false;                                                                  // CLKEXT (0x44)
  if (cmd == 0x08) IntOsc = true;                                                                   // CLKINT (0x48)
}
static void StoreWriteBytes(void)                                                                    // Memory write: the bytes are stored as they arrive (the transaction can last several packets)
{
  const uint32_t addr = Canon(((uint32_t)(Frame[0] & 0x3F) << 16) | ((uint32_t)Frame[1] << 8) | Frame[2]); if (addr == 0xFFFFFFFFu) return; const bool inCmd = (addr >= A_RAM_CMD) && (addr < A_RAM_CMD + 4096u);
  for (; FrameStored + 3 < FrameLen; FrameStored++)
  {
    uint32_t a = addr + (uint32_t)FrameStored; if (inCmd) a = A_RAM_CMD + ((addr - A_RAM_CMD + (uint32_t)FrameStored) & 4095u);
    StoreByte(a, Frame[3 + FrameStored]);
  }
}
static void EndFrame(SPIInterface_Packet* pk)
{
  if (FrameLen < 3) { ++BadFrames; return; }
  const unsigned kind = Frame[0] >> 6;
  uint32_t addr = ((uint32_t)(Frame[0] & 0x3F) << 16) | ((uint32_t)Frame[1] << 8) | Frame[2]; const uint32_t raw = addr;
  if (kind == 1) { if (FrameLen != 3 || Frame[2] != 0 || Frame[0] == 0x40) ++BadFrames; HostCommand(Frame[0], Frame[1]); return; } // 01000000 is not ACTIVE
  if (kind == 0)
  {
    if (FrameLen == 3 && addr == 0) { HostCommand(0x40, 0); return; }                               // ACTIVE
    addr = Canon(raw); if (addr == 0xFFFFFFFFu) { ++BadFrames; return; }                              // Register or memory that does not exist on this chip
    const size_t dummy = 1 + ((Mem[A_REG_SPI_WIDTH] & 4) ? 1 : 0);
    if (FrameLen < 3 + dummy + 1 || pk->RxData == NULL) { ++BadFrames; return; }
    const size_t n = FrameLen - 3 - dummy;
    if (RCount < 512) { RLog[RCount].addr = addr; RLog[RCount].n = (int)n; RLog[RCount].raw = raw; ++RCount; }
    memset(pk->RxData, 0, 3 + dummy);
    uint32_t cached = 0xFFFFFFFFu; uint32_t word = 0;
    for (size_t i = 0; i < n; i++)
    {
      const uint32_t a = addr + (uint32_t)i;
      if (IsRegArea(a)) { if ((a & ~3u) != cached) { cached = a & ~3u; word = RegReadWord(cached); } pk->RxData[3 + dummy + i] = (uint8_t)(word >> (8 * (a & 3u))); }
      else pk->RxData[3 + dummy + i] = (a < MEM_SIZE) ? Mem[a] : 0;
    }
    return;
  }
  if (kind != 2) { ++BadFrames; return; }
  addr = Canon(raw); if (addr == 0xFFFFFFFFu) { ++BadFrames; return; }
  const size_t n = FrameLen - 3;
  uint32_t first = 0; for (size_t i = 0; i < n && i < 4; i++) first |= (uint32_t)Frame[3 + i] << (8 * i);
  if (IsRegArea(addr) && WCount < 512) { WLog[WCount].addr = addr; WLog[WCount].n = (int)n; WLog[WCount].val = first; WLog[WCount].t = NowUs; WLog[WCount].raw = raw; ++WCount; }
  if (IsRegArea(addr) && addr == 0x302114u) { AckValue = Frame[3] & 0xFu; AckReads = AckAfterReads; }
  StoreWriteBytes();
  if ((addr == A_REG_CPURESET) && ((Frame[3] & 1u) != 0)) { ++CopResets; MwLeft = BlobLeft = 0; VidActive = VidPlaying = false; FifoSize = 0; } // Reset of the co-processor: its command and its media FIFO are forgotten
  if ((addr == A_REG_FIFO_WR) && VidActive) RunCop();
  if (IsRegArea(addr) && ((addr & ~3u) <= A_REG_CMD_WRITE) && (((addr + n - 1) & ~3u) >= A_REG_CMD_WRITE)) RunCop();   // REG_CMD_WRITE written: the co-processor runs
}
static eERRORRESULT FakeSpiInit(SPI_Interface* p, uint8_t cs, eSPIInterface_Mode mode, const uint32_t f) { (void)mode; (void)f; if ((void*)p != ExpectedSPI) ++BadPtr; if (cs != UsedCS) ++BadCS; return ERR_NONE; }
static SPIInterface_Packet DmaSpiPacket;
static eERRORRESULT SpiExecute(SPIInterface_Packet* const pk);
static eERRORRESULT FakeSpiTransfer(SPI_Interface* p, SPIInterface_Packet* const pk)
{
  ++SpiCalls; if ((void*)p != ExpectedSPI) ++BadPtr;
  if (NowUs < LogoUntil) ++LogoAccess;                                                                        // No access during CMD_LOGO
  if (pk->ChipSelect != UsedCS) ++BadCS;
  if ((pk->DataSize == 0) && (pk->TxData == NULL) && ((pk->Config.Value & SPI_USE_NON_BLOCKING) != 0)) // Check of the DMA state
  {
    ++DmaChecks; DmaTxn = SPI_TRANSACTION_NUMBER_GET(pk->Config.Value);
    if (DmaPending && (DmaResult == ERR_NONE)) { DmaPending = false; (void)SpiExecute(&DmaSpiPacket); }      // The transfer is made now: the buffers are used only at its end
    else if (DmaPending && (DmaResult != ERR__SPI_BUSY) && (DmaResult != ERR__SPI_OTHER_BUSY)) { DmaPending = false; FrameLen = FrameStored = 0; } // Failed transfer
    return (eERRORRESULT)DmaResult;
  }
  if (DmaPending) ++DmaIntrusions;                                                                            // Nothing else shall use the bus during a transfer
  if (DmaMode && ((pk->Config.Value & SPI_USE_NON_BLOCKING) != 0) && (pk->DataSize > 0))
  {
    if (DmaStartError != 0) { const int er = DmaStartError; DmaStartError = 0; return (eERRORRESULT)er; }
    ++DmaStarts; DmaSpiPacket = *pk; DmaPending = true; DmaResult = ERR__SPI_BUSY;
    pk->Config.Value = (uint16_t)((pk->Config.Value & 0x3FFu) | SPI_TRANSACTION_NUMBER_SET(++DmaNumber));
    return ERR__SPI_BUSY;
  }
  return SpiExecute(pk);
}
static eERRORRESULT SpiExecute(SPIInterface_Packet* const pk)
{
  if (SpiFailAt > 0 && --SpiFailAt == 0) { FrameLen = FrameStored = 0; return ERR__SPI_OTHER_BUSY; }
  NowUs += (uint64_t)SpiByteUs * pk->DataSize;
  if ((pk->DataSize > 0) && (pk->TxData == NULL) && (pk->RxData != NULL))                                   // Data of a read received alone, after the address and the dummy byte(s)
  {
    static uint8_t Rx[sizeof Frame]; const size_t before = FrameLen; uint8_t* const user = pk->RxData;
    if ((before + pk->DataSize > sizeof Frame) || !pk->Terminate) { ++BadFrames; FrameLen = FrameStored = 0; return ERR__BAD_DATA; }
    SPIInterface_Packet whole = *pk; whole.RxData = Rx; FrameLen += pk->DataSize; EndFrame(&whole);
    memcpy(user, &Rx[before], pk->DataSize); FrameLen = FrameStored = 0; return ERR_NONE;
  }
  if (pk->DataSize > 0 && pk->TxData != NULL) { if (FrameLen + pk->DataSize > sizeof Frame) { ++BadFrames; FrameLen = FrameStored = 0; return ERR__BAD_DATA; } memcpy(&Frame[FrameLen], pk->TxData, pk->DataSize); FrameLen += pk->DataSize; if (FrameLen >= 3 && (Frame[0] >> 6) == 2) StoreWriteBytes(); }
  if (pk->Terminate) { if (FrameLen > 0 || pk->DataSize > 0) EndFrame(pk); FrameLen = FrameStored = 0; }
  return ERR_NONE;
}
#ifdef FT8XX_I2C_DEFINED
// Fake of the I2C host interface (FT800/FT801): the same engine as the SPI fake. Write = start, address + write, 22-bit address with the prefix 10b, data..., stop (the packets without stop continue the transaction).
// Read = write of the address (prefix 00b, no stop), restart, address + read, data, stop: there is NO dummy byte on the I2C. Host command = prefix 01b, parameter, 00, stop. Protocol errors are counted in BadFrames
static eERRORRESULT FakeI2cInit(I2C_Interface* p, const uint32_t f) { if ((void*)p != ExpectedI2C) ++BadPtr; ++I2cInitCalls; I2cInitFreq = f; return ERR_NONE; }
static I2CInterface_Packet DmaI2cPacket;
static eERRORRESULT I2cExecute(I2CInterface_Packet* const pk);
static eERRORRESULT FakeI2cTransfer(I2C_Interface* p, I2CInterface_Packet* const pk)
{
  if ((void*)p != ExpectedI2C) ++BadPtr;
  ++SpiCalls;
  if ((pk->BufferSize == 0) && (pk->pBuffer == NULL) && ((pk->Config.Value & I2C_USE_NON_BLOCKING) != 0)) // Check of the DMA state
  {
    ++DmaChecks; DmaTxn = (int)I2C_TRANSACTION_NUMBER_GET(pk->Config.Value);
    if (DmaPending && (DmaResult == ERR_NONE)) { DmaPending = false; (void)I2cExecute(&DmaI2cPacket); }
    else if (DmaPending && (DmaResult != ERR__I2C_BUSY) && (DmaResult != ERR__I2C_OTHER_BUSY)) { DmaPending = false; FrameLen = FrameStored = 0; I2cOpen = 0; I2cReadPending = 0; }
    return (eERRORRESULT)DmaResult;
  }
  if (DmaPending) ++DmaIntrusions;
  if (DmaMode && ((pk->Config.Value & I2C_USE_NON_BLOCKING) != 0) && (pk->BufferSize > 0))
  {
    if (DmaStartError != 0) { const int er = DmaStartError; DmaStartError = 0; return (eERRORRESULT)er; }
    ++DmaStarts; DmaI2cPacket = *pk; DmaPending = true; DmaResult = ERR__I2C_BUSY;
    pk->Config.Value = (pk->Config.Value & ~(uint32_t)(I2C_TRANSACTION_NUMBER_Mask << I2C_TRANSACTION_NUMBER_Pos)) | I2C_TRANSACTION_NUMBER_SET(++DmaNumber);
    return ERR__I2C_BUSY;
  }
  return I2cExecute(pk);
}
static eERRORRESULT I2cExecute(I2CInterface_Packet* const pk)
{
  const unsigned type = I2C_TRANSFER_TYPE_GET(pk->Config.Value);
  SPIInterface_Packet Fake; memset(&Fake, 0, sizeof Fake);
  if (type == I2C_STOP_TRANSFER)                                                                    // Only the stop condition
  {
    if (!I2cOpen) ++BadFrames;
    if (FrameLen > 0) EndFrame(&Fake);
    FrameLen = FrameStored = 0; I2cOpen = 0; return ERR_NONE;
  }
  if ((pk->ChipAddr & I2C_ONLY_ADDR8_Mask) != UsedI2C) ++BadFrames;                                  // Wrong device address
  if (SpiFailAt > 0 && --SpiFailAt == 0) { FrameLen = FrameStored = 0; I2cOpen = 0; return ERR__I2C_OTHER_BUSY; }
  if ((pk->ChipAddr & I2C_READ_ORMASK) == 0)                                                        // Write
  {
    if (pk->Start) { if (I2cOpen) ++BadFrames; I2cOpen = 1; FrameLen = FrameStored = 0; }           // A new start while the previous transaction was not stopped
    else if (!I2cOpen) ++BadFrames;                                                                  // A continuation without a transaction
    if (FrameLen + pk->BufferSize > sizeof Frame) { ++BadFrames; FrameLen = FrameStored = 0; I2cOpen = 0; return ERR__BAD_DATA; }
    if (pk->BufferSize > 0) { memcpy(&Frame[FrameLen], pk->pBuffer, pk->BufferSize); FrameLen += pk->BufferSize; if (FrameLen >= 3 && (Frame[0] >> 6) == 2) StoreWriteBytes(); }
    if (type == I2C_WRITE_THEN_READ_FIRST_PART)                                                      // Address of a read: no stop, 3 bytes with the prefix 00b
    {
      if (pk->Stop || FrameLen != 3 || (Frame[0] >> 6) != 0) ++BadFrames;
      I2cReadPending = 1; return ERR_NONE;
    }
    if (pk->Stop) { if (FrameLen > 0) EndFrame(&Fake); FrameLen = FrameStored = 0; I2cOpen = 0; }
    return ERR_NONE;
  }
  //--- Read: restart after the address, stop at the end ---
  if (!I2cReadPending || !pk->Start || !pk->Stop || type != I2C_WRITE_THEN_READ_SECOND_PART || pk->BufferSize == 0 || pk->BufferSize > 4096) { ++BadFrames; FrameLen = FrameStored = 0; I2cOpen = 0; I2cReadPending = 0; return ERR__BAD_DATA; }
  I2cReadPending = 0;
  const size_t dummy = 1 + ((Mem[A_REG_SPI_WIDTH] & 4) ? 1 : 0);                                     // The fake engine is the SPI one: the dummy byte(s) are removed for the I2C
  static uint8_t Rx[3 + 2 + 4096]; Fake.RxData = Rx; FrameLen = 3 + dummy + pk->BufferSize;
  EndFrame(&Fake);
  memcpy(pk->pBuffer, &Rx[3 + dummy], pk->BufferSize);
  FrameLen = FrameStored = 0; I2cOpen = 0; return ERR_NONE;
}
#endif
static uint32_t FakeNowMs(void) { NowUs += 250; return (uint32_t)(NowUs / 1000u); }
static void FakeDelayUs(uint32_t us) { NowUs += us; }
static int YieldCalls; static void FakeYield(void) { ++YieldCalls; }

// --- fake of the PD pin (and Goodix pin)
static struct { eGPIO_State st; uint64_t t; } PdLog[32]; static int PdCount; 
#ifdef FT8XX_USE_GOODIX_TOUCH
static eERRORRESULT FakeGoodixSet(GPIO_Interface* p, const eGPIO_State s) { (void)p; if (GoodixCount < 16) { GoodixLog[GoodixCount].st = s; GoodixLog[GoodixCount].t = NowUs; ++GoodixCount; } return ERR_NONE; }
#endif
static eERRORRESULT FakePinSet(GPIO_Interface* p, const eGPIO_State s) { (void)p; if (PdCount < 32) { PdLog[PdCount].st = s; PdLog[PdCount].t = NowUs; ++PdCount; } return ERR_NONE; }

// --- helpers
static FT8XX Dev;
#ifdef USE_DYNAMIC_INTERFACE
static SPI_Interface SpiObj; static GPIO_Interface PdObj; static GPIO_Interface GoodixObj;
# ifdef FT8XX_I2C_DEFINED
static I2C_Interface I2cObj;
# endif
#endif
static void Setup(void)
{
  memset(&Dev, 0, sizeof Dev); ChipReset(); PdCount = 0; YieldCalls = 0;
#ifdef USE_DYNAMIC_INTERFACE
  memset(&SpiObj, 0, sizeof SpiObj); memset(&PdObj, 0, sizeof PdObj); Dev.PD = &PdObj; PdObj.fnGPIO_SetState = FakePinSet;
# ifdef FT8XX_I2C_DEFINED
  memset(&I2cObj, 0, sizeof I2cObj);
# endif
#else
  Dev.PD.fnGPIO_SetState = FakePinSet;
#endif
#ifdef FT8XX_I2C_DEFINED
  if (UseI2C)
  {
# ifdef FT8XX_BOTH_DEFINED
    Dev.Interface = FT8XX_INTERFACE_I2C;
# endif
    Dev.I2Caddress = UsedI2C; Dev.InterfaceClockSpeed = 1000000u;
# ifdef USE_DYNAMIC_INTERFACE
    Dev.I2C = &I2cObj; I2cObj.fnI2C_Init = FakeI2cInit; I2cObj.fnI2C_Transfer = FakeI2cTransfer; ExpectedI2C = &I2cObj;
# else
    Dev.I2C.fnI2C_Init = FakeI2cInit; Dev.I2C.fnI2C_Transfer = FakeI2cTransfer; ExpectedI2C = &Dev.I2C;
# endif
  }
  else
#endif
  {
#ifdef USE_DYNAMIC_INTERFACE
    Dev.SPI = &SpiObj; SpiObj.fnSPI_Init = FakeSpiInit; SpiObj.fnSPI_Transfer = FakeSpiTransfer; ExpectedSPI = &SpiObj;
#else
    Dev.SPI.fnSPI_Init = FakeSpiInit; Dev.SPI.fnSPI_Transfer = FakeSpiTransfer; ExpectedSPI = &Dev.SPI;
#endif
    Dev.SPIchipSelect = UsedCS; Dev.InterfaceClockSpeed = 8000000u;
  }
  Dev.fnGetCurrentms = FakeNowMs; Dev.fnDelayus = FakeDelayUs;
}
static FT8XX_Config Conf(void)
{
  FT8XX_Config c; memset(&c, 0, sizeof c);
  c.OscSource = FT8XX_EXTERNAL_OSC; c.FclkClockFrequency = FT8XX_FCLK_60MHz; c.SPIbitWidth = FT8XX_1bitSPI_STANDARD; c.DummyByteReadCount = FT8XX_ONE_DUMMY_BYTE_ON_READ;
  c.SysInterruptFlags = (setFT8XX_InterruptEvents)(FT8XX_INT_SWAP_EVENT | FT8XX_INT_TOUCH_EVENT);
  c.StartupPinsDirection = 0x00; c.StartupPinsLevel = 0x00;
  c.DisplayConfig.Hsize = 800; c.DisplayConfig.Hcycle = 928; c.DisplayConfig.Hoffset = 88; c.DisplayConfig.Hsync0 = 0; c.DisplayConfig.Hsync1 = 48;
  c.DisplayConfig.Vsize = 480; c.DisplayConfig.Vcycle = 525; c.DisplayConfig.Voffset = 32; c.DisplayConfig.Vsync0 = 0; c.DisplayConfig.Vsync1 = 3;
  c.DisplayConfig.Swizzle = 0; c.DisplayConfig.PCLKdiv = 2; c.DisplayConfig.PCLKpolarity = FT8XX_PCLK_FALLING_EDGE; c.DisplayConfig.ClkSpreadTime = FT8XX_CSPREAD_ADJUSTED_TIME; c.DisplayConfig.EnableDither = true; c.DisplayConfig.ScreenRotation = FT8XX_ROTATE_LANDSCAPE;
  c.TouchConfig.TouchCtrl = FT8XX_TOUCH_DEFAULT; c.TouchConfig.Mode = FT8XX_RES_TOUCH_CONTINUOUS;
  c.TouchConfig.Resistive.ADCmode = FT8XX_ADC_DIFFERENTIAL_MODE; c.TouchConfig.Resistive.ChargeTime = 6000; c.TouchConfig.Resistive.SettleTime = 3; c.TouchConfig.Resistive.ResThreshold = 1200; c.TouchConfig.Resistive.Oversample = 7; c.TouchConfig.Resistive.IgnoreShortCircuit = false; c.TouchConfig.Resistive.SamplerClock = 1;
  c.BacklightPWMfreqHz = 1000; c.BacklightPWMdutyCycle = 64;
  if (Chip & 1) { memset(&c.TouchConfig.Capacitive, 0, sizeof c.TouchConfig.Capacitive); c.TouchConfig.Mode = FT8XX_CAPA_TOUCH_CONTINUOUS; c.TouchConfig.Capacitive.I2Caddress = 0x38; } // The capacitive and resistive parameters share the same memory (union)
  return c;
}
#ifdef FT8XX_USE_FT80X
static FT8XX_Config Conf80(void)                                                                         // FT800 (Chip 4, resistive) or FT801 (Chip 5, capacitive)
{
  FT8XX_Config c = Conf(); c.Family = FT8XX_FAMILY_FT80X; c.FclkClockFrequency = FT8XX_FCLK_DEFAULT;
  c.DisplayConfig.Hsize = 480; c.DisplayConfig.Hcycle = 548; c.DisplayConfig.Hoffset = 43; c.DisplayConfig.Hsync0 = 0; c.DisplayConfig.Hsync1 = 41; c.DisplayConfig.Vsize = 272; c.DisplayConfig.Vcycle = 292; c.DisplayConfig.Voffset = 12; c.DisplayConfig.Vsync0 = 0; c.DisplayConfig.Vsync1 = 10;
  return c;
}
#endif
static FT8XX_Config ConfCap(void)
{
  FT8XX_Config c = Conf(); memset(&c.TouchConfig.Capacitive, 0, sizeof c.TouchConfig.Capacitive); c.TouchConfig.Mode = FT8XX_CAPA_TOUCH_CONTINUOUS; c.TouchConfig.Capacitive.I2Caddress = 0x38;
  return c;
}
#ifdef FT8XX_I2C_DEFINED
#  define FT80X_BUS_COUNT  2
#else
#  define FT80X_BUS_COUNT  1
#endif
static uint32_t RegVal(uint32_t addr) { return Rd32(addr); }
static int FindW(uint32_t addr, int from) { for (int i = from; i < WCount; i++) if (WLog[i].addr == addr) return i; return -1; }
static int LastW(uint32_t addr) { for (int i = WCount - 1; i >= 0; i--) if (WLog[i].addr == addr) return i; return -1; }
static int FindCop(uint32_t cmd, int from) { for (int i = from; i < CopCount; i++) if (CopLog[i].cmd == cmd) return i; return -1; }
static uint32_t V2II(uint32_t x, uint32_t y, uint32_t h, uint32_t c) { return (2u << 30) | ((x & 0x1FFu) << 21) | ((y & 0x1FFu) << 12) | ((h & 0x1Fu) << 7) | (c & 0x7Fu); }
static uint32_t V2F_PX(int32_t x, int32_t y) { return (1u << 30) | (((uint32_t)(x * 16) & 0x7FFFu) << 15) | ((uint32_t)(y * 16) & 0x7FFFu); }
static void Flush(void) { (void)FT8XX_CMD_WaitEndGPUprocess(&Dev); }
static void ResetLogs(void) { WCount = RCount = CopCount = DlCount = 0; SpiCalls = 0; }


// A display list of 'words' commands (TAG commands) sent one command at a time; returns the count of accepted commands and the first error
static int SendDisplayListWords(int words, eERRORRESULT* firstError)
{
  int accepted = 0; *firstError = ERR_NONE;
  for (int i = 0; i < words; i++)
  {
    const uint32_t w = FT8XX_TAG((uint32_t)(i & 0xFF)); const eERRORRESULT er = FT8XX_CMD_SendCommands(&Dev, &w, 1);
    if (er != ERR_NONE) { *firstError = er; break; }
    ++accepted;
  }
  return accepted;
}

//=============================================================================
// Transfers with DMA
//=============================================================================
static uint8_t DmaData[1024], DmaBack[1024];
static uint32_t DmaCmds[600];

static void DmaStart(bool dmaInterface)                                    // New device, initialized, with or without a DMA in its interface
{
  Setup(); FT8XX_Config c = Conf();
#ifdef FT8XX_USE_FT80X
  if (Chip >= 4) c = Conf80();
#endif
  const eERRORRESULT e = Init_FT8XX(&Dev, &c); CHECK(e == ERR_NONE, "initialization (%d)", (int)ERR_ERROR_Get(e));
  Flush(); ResetLogs(); BadFrames = 0; DmaChecks = 0; DmaMode = dmaInterface;
  for (int i = 0; i < 1024; i++) DmaData[i] = (uint8_t)(i * 7 + 3);
  for (int i = 0; i < 600; i++) DmaCmds[i] = FT8XX_TAG(i & 0xFF);
}
static bool DlIs(int from, int count, int first)                           // The display list received from 'from' is the 'count' commands of DmaCmds from 'first'
{
  for (int i = 0; i < count; i++) if (DlLog[from + i] != DmaCmds[first + i]) return false;
  return true;
}

static void TestDMA(const eERRORRESULT Busy, const eERRORRESULT OtherBusy)
{
  eERRORRESULT e; uint32_t v; const uint32_t Chk = (uint32_t)Busy; (void)Chk;
  //--- Interface without DMA: the functions are blocking ---
  DmaStart(false);
  e = FT8XX_WriteMemoryWithDMA(&Dev, 100, DmaData, 1001); CHECK(e == ERR_NONE && memcmp(&Mem[100], DmaData, 1001) == 0 && Mem[1101] == 0 && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig) && BadFrames == 0, "no DMA: WriteMemoryWithDMA writes 1001 bytes at once and returns ERR_NONE");
  memset(DmaBack, 0, sizeof DmaBack); e = FT8XX_ReadMemoryWithDMA(&Dev, 100, DmaBack, 1001); CHECK(e == ERR_NONE && memcmp(DmaBack, DmaData, 1001) == 0 && DmaBack[1001] == 0 && BadFrames == 0, "no DMA: ReadMemoryWithDMA reads them back");
  { const uint32_t w0 = Rd32(A_REG_CMD_WRITE); e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 100); Flush();
    CHECK(e == ERR_NONE && Rd32(A_REG_CMD_WRITE) == ((w0 + 400u) & 4095u) && DlCount == 100 && DlIs(0, 100, 0) && DmaChecks == 0, "no DMA: SendCommandsWithDMA sends 100 commands and updates the write pointer"); }

  //--- Memory write ---
  DmaStart(true);
  e = FT8XX_WriteMemoryWithDMA(&Dev, 200, DmaData, 1000);
  CHECK(ERR_ERROR_Get(e) == Busy && FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig) && FT8XX_TRANSACTION_NUMBER_GET(Dev.InternalConfig) == DmaNumber && DmaStarts == 1 && Mem[200] == 0 && Mem[1199] == 0, "write with DMA: busy returned, flag and transaction number saved, one transfer of 1000 bytes");
  { const int calls = SpiCalls;
    e = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_ID, &v); CHECK(ERR_ERROR_Get(e) == Busy && SpiCalls == calls + 1 && DmaTxn == DmaNumber, "in progress: ReadRegister only checks the transfer and returns busy");
    CHECK(ERR_ERROR_Get(FT8XX_WriteRegister(&Dev, RegFT8XX_REG_PWM_DUTY, 1)) == Busy && ERR_ERROR_Get(FT8XX_SendInternalCommand(&Dev, CmdFT8XX_STANDBY, 0)) == Busy && ERR_ERROR_Get(FT8XX_WriteMemory(&Dev, 0, DmaData, 4)) == Busy
       && ERR_ERROR_Get(FT8XX_ReadMemory(&Dev, 0, DmaBack, 4)) == Busy && ERR_ERROR_Get(FT8XX_CMD_StartUpdate(&Dev)) == Busy && ERR_ERROR_Get(FT8XX_CMD_WaitEndGPUprocess(&Dev)) == Busy && ERR_ERROR_Get(FT8XX_CMD_CheckTheSpaceAvailable(&Dev, 4, false)) == Busy
       && ERR_ERROR_Get(FT8XX_SetColor(&Dev, 1, 2, 3)) == Busy && ERR_ERROR_Get(FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0, DmaData, 8, NULL, NULL)) == Busy && Dev.Cache.UpdateCount == 0, "in progress: the other functions that use the bus return busy");
    CHECK(ERR_ERROR_Get(FT8XX_WriteMemoryWithDMA(&Dev, 2000, DmaData, 8)) == OtherBusy && ERR_ERROR_Get(FT8XX_ReadMemoryWithDMA(&Dev, 0, DmaBack, 8)) == OtherBusy && ERR_ERROR_Get(FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 1)) == OtherBusy && DmaStarts == 1, "in progress: a new transfer with DMA returns 'other busy' and starts nothing");
    CHECK(DmaIntrusions == 0, "nothing else than the checks used the bus during the transfer (%d)", DmaIntrusions); }
  CHECK(ERR_ERROR_Get(FT8XX_CheckDMA(&Dev)) == Busy && Mem[200] == 0, "CheckDMA: still busy");
  DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev); CHECK(e == ERR_NONE && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig) && memcmp(&Mem[200], DmaData, 1000) == 0 && Mem[199] == 0 && Mem[1200] == 0 && BadFrames == 0, "end of the transfer: ERR_NONE, the 1000 bytes are in the memory");
  { const int checks = DmaChecks; e = FT8XX_CheckDMA(&Dev); CHECK(e == ERR_NONE && DmaChecks == checks, "no transfer in progress: ERR_NONE without any access"); }

  //--- Memory read, ended by another function ---
  memset(DmaBack, 0, sizeof DmaBack); e = FT8XX_ReadMemoryWithDMA(&Dev, 200, DmaBack, 513);
  CHECK(ERR_ERROR_Get(e) == Busy && DmaBack[0] == 0 && DmaBack[512] == 0, "read with DMA: busy returned, the buffer is not filled yet");
  DmaResult = ERR_NONE; v = 0; e = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_ID, &v);
  CHECK(e == ERR_NONE && v == 0x7C && memcmp(DmaBack, DmaData, 513) == 0 && DmaBack[513] == 0 && DmaIntrusions == 0 && BadFrames == 0, "a register read after the end of the transfer finishes it first (data received, REG_ID read)");

  //--- Commands outside an update ---
  DmaStart(true);
  { const uint32_t w0 = Rd32(A_REG_CMD_WRITE);
    e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 50);
    CHECK(ERR_ERROR_Get(e) == Busy && Rd32(A_REG_CMD_WRITE) == w0 && Dev.Cache.WriteBufferPointer == w0 && DlCount == 0 && FT8XX_DMA_CMD_WORDS_GET(Dev.InternalConfig) == 50, "commands with DMA: busy, the write pointer does not move before the end");
    CHECK(ERR_ERROR_Get(FT8XX_CheckDMA(&Dev)) == Busy && Rd32(A_REG_CMD_WRITE) == w0 && FT8XX_DMA_CMD_WORDS_GET(Dev.InternalConfig) == 50, "still busy: nothing changes");
    DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev);
    CHECK(e == ERR_NONE && FT8XX_DMA_CMD_WORDS_GET(Dev.InternalConfig) == 0 && Rd32(A_REG_CMD_WRITE) == w0 + 200u && Dev.Cache.WriteBufferPointer == w0 + 200u && DlCount == 50 && DlIs(0, 50, 0) && BadFrames == 0 && DmaIntrusions == 0, "end: CheckDMA() writes the write pointer, the 50 commands are executed once"); Flush();
    //--- Ended by a function that writes the write pointer ---
    e = FT8XX_CMD_SendCommandsWithDMA(&Dev, &DmaCmds[50], 20); DmaResult = ERR_NONE; e = FT8XX_CMD_WaitEndGPUprocess(&Dev);
    CHECK(e == ERR_NONE && Rd32(A_REG_CMD_WRITE) == w0 + 280u && DlCount == 70 && DlIs(50, 20, 50), "ended by WaitEndGPUprocess(): the pointer goes forward only, the commands are executed once (pointer %u)", (unsigned)Rd32(A_REG_CMD_WRITE));
    e = FT8XX_CMD_SendCommandsWithDMA(&Dev, &DmaCmds[70], 10); DmaResult = ERR_NONE; e = FT8XX_WriteRegister(&Dev, RegFT8XX_REG_PWM_DUTY, 9); Flush();
    CHECK(e == ERR_NONE && DlCount == 80 && DlIs(70, 10, 70) && Rd32(A_REG_CMD_WRITE) == w0 + 320u, "ended by WriteRegister(): same result");
    e = FT8XX_CMD_SendCommandsWithDMA(&Dev, &DmaCmds[80], 10); DmaResult = ERR_NONE; e = FT8XX_CMD_SendCommands(&Dev, &DmaCmds[90], 5); Flush();
    CHECK(e == ERR_NONE && DlCount == 95 && DlIs(80, 15, 80) && Rd32(A_REG_CMD_WRITE) == w0 + 380u && BadFrames == 0, "ended by SendCommands(): the blocking commands follow those of the DMA");
    //--- Wrap of the command buffer ---
    int sent = 95; bool ok = true;
    for (int k = 0; k < 4; k++) { DlCount = 0; e = FT8XX_StartDisplayList(&Dev); Flush(); DlCount = 0; e = FT8XX_CMD_SendCommandsWithDMA(&Dev, &DmaCmds[0], 450); ok = ok && (ERR_ERROR_Get(e) == Busy); DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev); Flush(); ok = ok && (e == ERR_NONE) && (DlCount == 450) && DlIs(0, 450, 0); sent += 450; }
    CHECK(ok && Rd32(A_REG_CMD_WRITE) == Dev.Cache.WriteBufferPointer && BadFrames == 0, "4 blocks of 450 commands with DMA: the command buffer wraps, all executed (%d commands)", sent); }

  //--- Commands inside an update ---
  DmaStart(true);
  { const uint32_t w0 = Rd32(A_REG_CMD_WRITE);
    e = FT8XX_CMD_StartUpdate(&Dev); e = (e == ERR_NONE) ? FT8XX_CMD_SendCommands(&Dev, &DmaCmds[0], 3) : e; e = (e == ERR_NONE) ? FT8XX_CMD_SendCommandsWithDMA(&Dev, &DmaCmds[3], 40) : e;
    CHECK(ERR_ERROR_Get(e) == Busy && Dev.Cache.UpdateCount == 1, "commands with DMA inside an update: busy");
    CHECK(ERR_ERROR_Get(FT8XX_CMD_EndUpdate(&Dev)) == Busy && Dev.Cache.UpdateCount == 1 && ERR_ERROR_Get(FT8XX_CMD_SendCommands(&Dev, DmaCmds, 1)) == Busy && ERR_ERROR_Get(FT8XX_CMD_AbortUpdate(&Dev)) == Busy && Dev.Cache.UpdateCount == 1 && DmaIntrusions == 0, "in progress: EndUpdate, SendCommands and AbortUpdate return busy and do nothing");
    DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev); CHECK(e == ERR_NONE && Rd32(A_REG_CMD_WRITE) == w0 && Dev.Cache.WriteBufferPointer == w0 + 172u, "end: the update goes on, the device is not told yet");
    e = FT8XX_CMD_SendCommands(&Dev, &DmaCmds[43], 2); e = (e == ERR_NONE) ? FT8XX_CMD_EndUpdate(&Dev) : e; Flush();
    CHECK(e == ERR_NONE && Rd32(A_REG_CMD_WRITE) == w0 + 180u && DlCount == 45 && DlIs(0, 45, 0) && BadFrames == 0, "EndUpdate: the 45 commands (blocking, DMA, blocking) are executed in order"); }
  { e = FT8XX_CMD_StartUpdate(&Dev); e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 5); const uint32_t w0 = Rd32(A_REG_CMD_WRITE); DlCount = 0; DmaResult = ERR_NONE; e = FT8XX_CMD_AbortUpdate(&Dev); Flush();
    CHECK(e == ERR_NONE && Dev.Cache.UpdateCount == 0 && Rd32(A_REG_CMD_WRITE) == w0 && Dev.Cache.WriteBufferPointer == w0 && DlCount == 0 && BadFrames == 0, "AbortUpdate after the end of the transfer: its commands are discarded"); }

  //--- Errors ---
  DmaStart(true);
  { const uint32_t w0 = Rd32(A_REG_CMD_WRITE);
    DmaStartError = OtherBusy; e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 5);
    CHECK(ERR_ERROR_Get(e) == OtherBusy && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig) && FT8XX_DMA_CMD_WORDS_GET(Dev.InternalConfig) == 0 && FrameLen == 0 && I2cOpen == 0, "start refused (commands): the error is returned, no flag, the transaction is closed");
    DmaStartError = OtherBusy; e = FT8XX_WriteMemoryWithDMA(&Dev, 0, DmaData, 8); CHECK(ERR_ERROR_Get(e) == OtherBusy && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig) && FrameLen == 0 && I2cOpen == 0, "start refused (write): same");
    e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 5); DmaResult = ERR__BAD_DATA; e = FT8XX_CheckDMA(&Dev);
    CHECK(ERR_ERROR_Get(e) == ERR__BAD_DATA && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig) && FT8XX_DMA_CMD_WORDS_GET(Dev.InternalConfig) == 0 && Rd32(A_REG_CMD_WRITE) == w0 && Dev.Cache.WriteBufferPointer == w0 && DlCount == 0, "failed transfer: the error is returned, the commands are not queued");
    BadFrames = 0; e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 5); DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev); Flush(); CHECK(e == ERR_NONE && DlCount == 5 && DlIs(0, 5, 0) && BadFrames == 0, "the next transfer works");
    const int starts = DmaStarts;
    CHECK(FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 0) == ERR_NONE && FT8XX_WriteMemoryWithDMA(&Dev, 0, DmaData, 0) == ERR_NONE && FT8XX_ReadMemoryWithDMA(&Dev, 0, DmaBack, 0) == ERR_NONE && ERR_ERROR_Get(FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 1024)) == ERR__OUT_OF_RANGE
       && ERR_ERROR_Get(FT8XX_WriteMemoryWithDMA(&Dev, 0x3FFFFFu, DmaData, 8)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_ReadMemoryWithDMA(&Dev, 0x3FFFFFu, DmaBack, 8)) == ERR__PARAMETER_ERROR && DmaStarts == starts, "size 0: nothing to do; 1024 commands and addresses out of the memory refused");
    e = FT8XX_CMD_StartUpdate(&Dev); CHECK(ERR_ERROR_Get(FT8XX_WriteMemoryWithDMA(&Dev, 0, DmaData, 4)) == ERR__NOT_AVAILABLE && ERR_ERROR_Get(FT8XX_ReadMemoryWithDMA(&Dev, 0, DmaBack, 4)) == ERR__NOT_AVAILABLE, "no memory transfer during an update"); e = FT8XX_CMD_EndUpdate(&Dev); }
#ifdef FT8XX_CHECK_DL_OVERFLOW
  { Flush(); e = FT8XX_StartDisplayList(&Dev); Flush(); int total = 0; while (total < 1800) { e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 450); DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev); Flush(); total += 450; }
    const int starts = DmaStarts; e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 450); CHECK(ERR_ERROR_Get(e) == ERR__OVERFLOW && DmaStarts == starts && Rd32(A_REG_CMD_READ) != 0xFFFu, "display list overflow check: refused before the transfer"); }
#endif
#ifdef CHECK_NULL_PARAM
  CHECK(ERR_ERROR_Get(FT8XX_CMD_SendCommandsWithDMA(NULL, DmaCmds, 1)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_CMD_SendCommandsWithDMA(&Dev, NULL, 1)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_WriteMemoryWithDMA(&Dev, 0, NULL, 1)) == ERR__PARAMETER_ERROR
     && ERR_ERROR_Get(FT8XX_ReadMemoryWithDMA(NULL, 0, DmaBack, 1)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_ReadMemoryWithDMA(&Dev, 0, NULL, 1)) == ERR__PARAMETER_ERROR, "transfers with DMA: NULL pointers refused");
#endif
  //--- A new initialization forgets the transfer in progress ---
  e = FT8XX_WriteMemoryWithDMA(&Dev, 0, DmaData, 8); DmaPending = false; FrameLen = FrameStored = 0; I2cOpen = 0; { FT8XX_Config c = Conf();
#ifdef FT8XX_USE_FT80X
    if (Chip >= 4) c = Conf80();
#endif
    e = Init_FT8XX(&Dev, &c); CHECK(e == ERR_NONE && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig), "initialization after a lost transfer: the driver is usable again"); }
}

//=============================================================================
// CMD_MEMWRITE, CMD_REGREAD, CMD_GETPTR
//=============================================================================
static uint8_t MwData[10000];

static bool MwDone(uint32_t addr, uint32_t size)                            // The bytes are written, the neighbors are not changed
{
  if ((Mem[addr - 1] != 0xEE) || (Mem[addr + size] != 0xEE)) return false;
  return memcmp(&Mem[addr], MwData, size) == 0;
}

static void TestCopMemory(const eERRORRESULT Busy)
{
  eERRORRESULT e; uint32_t v;
  for (int i = 0; i < 10000; i++) MwData[i] = (uint8_t)(i * 11 + 5);

  //--- CMD_MEMWRITE ---
  DmaStart(false);
  { const uint32_t w0 = Rd32(A_REG_CMD_WRITE); memset(&Mem[0x100], 0xEE, 64);
    e = FT8XX_MemWrite(&Dev, 0x101, MwData, 9, true);
    const int i = FindCop(0x1A, 0);
    CHECK(e == ERR_NONE && MwDone(0x101, 9) && i >= 0 && CopLog[i].a[0] == 0x101 && CopLog[i].a[1] == 9 && MwBadPad == 0 && MwLeft == 0 && Rd32(A_REG_CMD_WRITE) == ((w0 + 24u) & 4095u) && Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE) && BadFrames == 0,
          "MemWrite: CMD_MEMWRITE(ptr, num), 9 bytes at an odd address, padded with 0 (24 bytes of commands)"); }
  { const uint32_t Sizes[] = { 1, 2, 3, 4, 5, 63, 64, 65, 67, 127, 128, 129, 1001, 4092, 4096 }; int Bad = 0;
    for (size_t k = 0; k < sizeof Sizes / sizeof Sizes[0]; k++)
    {
      const uint32_t n = Sizes[k], w0 = Rd32(A_REG_CMD_WRITE); memset(&Mem[0x1000], 0xEE, 4200);
      e = FT8XX_MemWrite(&Dev, 0x1001, MwData, n, true);
      if ((e != ERR_NONE) || (MwDone(0x1001, n) == false) || (Rd32(A_REG_CMD_WRITE) != ((w0 + 12u + ((n + 3u) & ~3u)) & 4095u)) || (MwBadPad != 0) || (MwLeft != 0)) ++Bad;
    }
    CHECK(Bad == 0 && BadFrames == 0, "MemWrite: sizes 1 to 4096, around the size of a part (%d wrong)", Bad); }
  { memset(&Mem[0x10000], 0xEE, 10100); CopStall = true; StallReads = 5; e = FT8XX_MemWrite(&Dev, 0x10001, MwData, 10000, true); CopStall = false;
    CHECK(e == ERR_NONE && MwDone(0x10001, 10000) && MwLeft == 0 && BadFrames == 0 && Rd32(A_REG_CMD_WRITE) == Dev.Cache.WriteBufferPointer, "MemWrite: 10000 bytes, more than the command buffer, with a slow co-processor"); }
  { Flush(); memset(&Mem[0x100], 0xEE, 64); CopStall = true; e = FT8XX_MemWrite(&Dev, 0x101, MwData, 8, false); const bool queued = (Mem[0x101] == 0xEE); CopStall = false; Flush();
    CHECK(e == ERR_NONE && queued && MwDone(0x101, 8), "MemWrite without wait: the function returns before the execution"); }
  { const uint32_t Reg = RegFT8XX_REG_PWM_DUTY; const uint8_t d[4] = { 77, 0, 0, 0 }; ResetLogs(); e = FT8XX_MemWrite(&Dev, Reg, d, 4, true);
    v = 0; const eERRORRESULT e2 = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_PWM_DUTY, &v);
    CHECK(e == ERR_NONE && e2 == ERR_NONE && v == 77 && Rd32(A_REG_CMD_READ) != 0xFFFu, "MemWrite of a register (the address of the enum, translated on a FT80X)"); }

  //--- CMD_MEMWRITE inside an update ---
  { Flush(); const uint32_t w0 = Rd32(A_REG_CMD_WRITE); memset(&Mem[0x100], 0xEE, 200); const uint32_t tag = FT8XX_TAG(5); ResetLogs();
    e = FT8XX_CMD_StartUpdate(&Dev); e = (e == ERR_NONE) ? FT8XX_CMD_SendCommands(&Dev, &tag, 1) : e; e = (e == ERR_NONE) ? FT8XX_MemWrite(&Dev, 0x101, MwData, 130, true) : e;
    const bool held = (e == ERR_NONE) && (Mem[0x101] == 0xEE) && (Rd32(A_REG_CMD_WRITE) == w0) && (Dev.Cache.UpdateCount == 1);
    e = FT8XX_CMD_EndUpdate(&Dev); Flush();
    CHECK(held && e == ERR_NONE && MwDone(0x101, 130) && DlCount == 1 && Rd32(A_REG_CMD_WRITE) == ((w0 + 4u + 12u + 132u) & 4095u) && BadFrames == 0, "MemWrite in an update ('wait' ignored): in the same burst, executed after EndUpdate"); }
  { Flush(); memset(&Mem[0x1000], 0xEE, 4200); e = FT8XX_CMD_StartUpdate(&Dev); const uint32_t w0 = Dev.Cache.WriteBufferPointer;
    const eERRORRESULT TooLong = FT8XX_MemWrite(&Dev, 0x1001, MwData, 4081, false); const bool none = (Dev.Cache.WriteBufferPointer == w0);
    e = (e == ERR_NONE) ? FT8XX_MemWrite(&Dev, 0x1001, MwData, 4080, false) : e; e = (e == ERR_NONE) ? FT8XX_CMD_EndUpdate(&Dev) : e; Flush();
    CHECK(ERR_ERROR_Get(TooLong) == ERR__OUT_OF_RANGE && none && e == ERR_NONE && MwDone(0x1001, 4080) && BadFrames == 0, "in an update: 4080 bytes fit in an empty command buffer, 4081 are refused and nothing is sent"); }
  { Flush(); memset(&Mem[0x1000], 0xEE, 4200); CopStall = true; uint32_t fill[490]; for (int i = 0; i < 490; i++) fill[i] = FT8XX_NOP;
    e = FT8XX_CMD_SendCommands(&Dev, fill, 490); e = (e == ERR_NONE) ? FT8XX_CMD_SendCommands(&Dev, fill, 490) : e;  // 3920 bytes pending: 172 bytes free
    e = (e == ERR_NONE) ? FT8XX_CMD_StartUpdate(&Dev) : e; const uint32_t w0 = Dev.Cache.WriteBufferPointer;
    const eERRORRESULT NoRoom = FT8XX_MemWrite(&Dev, 0x1001, MwData, 161, false); const bool none = (Dev.Cache.WriteBufferPointer == w0);
    e = (e == ERR_NONE) ? FT8XX_MemWrite(&Dev, 0x1001, MwData, 160, false) : e; e = (e == ERR_NONE) ? FT8XX_CMD_EndUpdate(&Dev) : e; CopStall = false; Flush();
    CHECK(ERR_ERROR_Get(NoRoom) == ERR__NOT_ENOUGH_SPACE && none && e == ERR_NONE && MwDone(0x1001, 160) && BadFrames == 0, "in an update with 172 bytes free: 161 bytes are refused (nothing sent), 160 bytes fit"); }
  { const int calls = SpiCalls;
    CHECK(FT8XX_MemWrite(&Dev, 0x100, MwData, 0, true) == ERR_NONE && ERR_ERROR_Get(FT8XX_MemWrite(&Dev, 0x3FFFFF, MwData, 8, true)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_MemWrite(&Dev, 0x100, MwData, 0x400000u, true)) == ERR__PARAMETER_ERROR && SpiCalls == calls,
          "MemWrite: size 0 does nothing, addresses out of the memory are refused without any access"); }
#ifdef FT8XX_USE_FT80X
  if (Chip >= 4)
  {
    const int calls = SpiCalls; v = 0x55;
    CHECK(ERR_ERROR_Get(FT8XX_MemWrite(&Dev, RegFT8XX_REG_MEDIAFIFO_READ, MwData, 4, true)) == ERR__NOT_SUPPORTED && ERR_ERROR_Get(FT8XX_RegRead(&Dev, RegFT8XX_REG_MEDIAFIFO_READ, &v)) == ERR__NOT_SUPPORTED && v == 0x55 && SpiCalls == calls, "FT80X: a register that does not exist is refused");
  }
#endif

  //--- CMD_REGREAD ---
  { Flush(); ResetLogs(); v = 0; e = FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &v); const int i = FindCop(0x19, 0);
    CHECK(e == ERR_NONE && v == 0x7C && i >= 0 && BadFrames == 0, "RegRead: REG_ID read by the co-processor (CMD_REGREAD(ptr, result))");
    uint32_t t1 = 0, t2 = 0; e = FT8XX_RegRead(&Dev, RegFT8XX_REG_CLOCK, &t1); e = (e == ERR_NONE) ? FT8XX_RegRead(&Dev, RegFT8XX_REG_CLOCK, &t2) : e;
    CHECK(e == ERR_NONE && t2 > t1, "RegRead: REG_CLOCK increases (%u, %u)", (unsigned)t1, (unsigned)t2); }
  { int Bad = 0;                                                             // The command at every position around the end of the command buffer: the result wraps
    for (uint32_t pos = 4072; pos <= 4100; pos += 4)
    {
      const uint32_t nop = FT8XX_NOP; Flush(); for (int g = 0; g < 1100 && Dev.Cache.WriteBufferPointer != (pos & 4095u); g++) (void)FT8XX_CMD_SendCommands(&Dev, &nop, 1); Flush();
      uint32_t id = 0, end = 0; Wr32(A_REG_CMD_DL, 0); InflateEnd = 0xA5000u + pos;
      if ((Dev.Cache.WriteBufferPointer != (pos & 4095u)) || (FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &id) != ERR_NONE) || (id != 0x7C)) ++Bad;
      Flush(); for (int g = 0; g < 1100 && Dev.Cache.WriteBufferPointer != (pos & 4095u); g++) (void)FT8XX_CMD_SendCommands(&Dev, &nop, 1); Flush();
      if ((FT8XX_GetPtr(&Dev, &end) != ERR_NONE) || (end != 0xA5000u + pos)) ++Bad;
    }
    CHECK(Bad == 0 && BadFrames == 0, "RegRead and GetPtr at the end of the command buffer: the result is read after the wrap (%d wrong)", Bad); }

  //--- CMD_GETPTR ---
  { Flush(); ResetLogs(); InflateEnd = 0x012345u; v = 0; e = FT8XX_GetPtr(&Dev, &v); CHECK(e == ERR_NONE && v == 0x012345u && FindCop(0x23, 0) >= 0 && BadFrames == 0, "GetPtr: the end address given by CMD_GETPTR"); }

  //--- In an update, in error ---
  { Flush(); e = FT8XX_CMD_StartUpdate(&Dev); const uint32_t w0 = Dev.Cache.WriteBufferPointer;
    const bool refused = (ERR_ERROR_Get(FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &v)) == ERR__NOT_AVAILABLE) && (ERR_ERROR_Get(FT8XX_GetPtr(&Dev, &v)) == ERR__NOT_AVAILABLE);
    CHECK(refused && Dev.Cache.WriteBufferPointer == w0, "RegRead and GetPtr are not available in an update, nothing is sent"); e = FT8XX_CMD_EndUpdate(&Dev); }
  { Flush(); CopFail = true; v = 0x55; e = FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &v); CHECK(ERR_ERROR_Get(e) == ERR__COPROCESSOR_ERROR && v == 0x55, "co-processor error: returned, no value"); }
#ifdef CHECK_NULL_PARAM
  CHECK(ERR_ERROR_Get(FT8XX_MemWrite(NULL, 0, MwData, 1, false)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_MemWrite(&Dev, 0, NULL, 1, false)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_RegRead(NULL, RegFT8XX_REG_ID, &v)) == ERR__PARAMETER_ERROR
     && ERR_ERROR_Get(FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_GetPtr(NULL, &v)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_GetPtr(&Dev, NULL)) == ERR__PARAMETER_ERROR, "NULL pointers refused");
#endif

  //--- Results asked after a transfer of commands with DMA ---
  DmaStart(true);
  { for (int i = 0; i < 100; i++) Mem[0x2000 + i] = (uint8_t)(i * 5 + 2);
    InflateEnd = 0x4321u; LastImg.addr = 0x3000; LastImg.w = 12; LastImg.h = 34;
    e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 10);
    CHECK(ERR_ERROR_Get(e) == Busy && ERR_ERROR_Get(FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &v)) == Busy && ERR_ERROR_Get(FT8XX_GetPtr(&Dev, &v)) == Busy && ERR_ERROR_Get(FT8XX_MemWrite(&Dev, 0x100, MwData, 4, false)) == Busy && DmaIntrusions == 0, "transfer in progress: busy, nothing is sent");
    DmaResult = ERR_NONE; uint32_t id = 0; e = FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &id); CHECK(e == ERR_NONE && id == 0x7C, "RegRead right after the end of the transfer: the value (%08X)", (unsigned)id);
    e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 10); DmaResult = ERR_NONE; v = 0; e = FT8XX_GetPtr(&Dev, &v); CHECK(e == ERR_NONE && v == 0x4321u, "GetPtr right after the end of the transfer: the address (%08X)", (unsigned)v);
    e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 10); DmaResult = ERR_NONE; v = 0; e = FT8XX_MemCRC(&Dev, 0x2000, 100, &v); CHECK(e == ERR_NONE && v == Crc32(&Mem[0x2000], 100), "MemCRC right after the end of the transfer: the CRC");
    uint32_t addr = 0; uint16_t w = 0, h = 0; e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 10); DmaResult = ERR_NONE; e = FT8XX_GetImageProperties(&Dev, &addr, &w, &h);
    CHECK(e == ERR_NONE && addr == 0x3000u + 12u * 34u * 2u && w == 12 && h == 34 && BadFrames == 0, "GetImageProperties right after the end of the transfer: the properties (%u x %u)", w, h); }
}

//=============================================================================
// CMD_INFLATE, video, data of a command, reset of the co-processor, media FIFO
//=============================================================================
static uint8_t Stream[20004];

static void StreamFill(void) { for (int i = 0; i < 20004; i++) Stream[i] = (uint8_t)(i * 13 + 1); }

static bool Inflated(uint32_t addr, const uint8_t* src, uint32_t n)          // The stream received is the data and nothing else has been written around
{
  return (BlobLen == n) && (memcmp(Blob, src, n) == 0) && (BlobBadPad == 0) && (BlobLeft == 0) && (Mem[addr - 1] == 0xEE) && (Mem[addr + n] == 0xEE) && (memcmp(&Mem[addr], src, n) == 0);
}

static void TestInflate(const eERRORRESULT Busy)
{
  eERRORRESULT e; uint32_t end;
  StreamFill();
  DmaStart(false);
  { const uint32_t Sizes[] = { 1, 2, 3, 4, 5, 63, 64, 65, 1000, 4084, 4092, 4097, 20000 }; int Bad = 0;
    for (size_t k = 0; k < sizeof Sizes / sizeof Sizes[0]; k++)
    {
      const uint32_t n = Sizes[k], w0 = Rd32(A_REG_CMD_WRITE); memset(&Mem[0x1000], 0xEE, 20100); Stream[1] = 0x78; BlobExpect = n; end = 0;
      e = FT8XX_Inflate(&Dev, 0x1001, &Stream[1], n, &end);                  // The data is at an odd address
      if ((e != ERR_NONE) || (end != 0x1001u + n) || (Inflated(0x1001, &Stream[1], n) == false) || (Rd32(A_REG_CMD_WRITE) != ((w0 + 8u + ((n + 3u) & ~3u) + 8u) & 4095u))) ++Bad; // + CMD_GETPTR
    }
    const int i = FindCop(0x22, 0);
    CHECK(Bad == 0 && i >= 0 && CopLog[i].a[0] == 0x1001 && BadFrames == 0, "Inflate: CMD_INFLATE(ptr), sizes 1 to 20000, padded with 0, the end address (%d wrong)", Bad); }
  { memset(&Mem[0x1000], 0xEE, 12100); Stream[0] = 0x78; BlobExpect = 10003; const uint32_t w0 = Rd32(A_REG_CMD_WRITE);
    e = FT8XX_Inflate(&Dev, 0x1001, NULL, 0, NULL); const bool started = (e == ERR_NONE) && (BlobLeft == 10003) && (Rd32(A_REG_CMD_WRITE) == ((w0 + 8u) & 4095u));
    e = (e == ERR_NONE) ? FT8XX_CMD_SendData(&Dev, &Stream[0], 4000) : e; e = (e == ERR_NONE) ? FT8XX_CMD_SendData(&Dev, &Stream[4000], 6000) : e; e = (e == ERR_NONE) ? FT8XX_CMD_SendData(&Dev, &Stream[10000], 3) : e;
    end = 0; e = (e == ERR_NONE) ? FT8XX_GetPtr(&Dev, &end) : e;
    CHECK(started && e == ERR_NONE && end == 0x1001u + 10003u && Inflated(0x1001, Stream, 10003), "Inflate by parts: the command alone, then FT8XX_CMD_SendData() (4000, 6000 and 3 bytes), then GetPtr"); }
  { memset(&Mem[0x1000], 0xEE, 20100); Stream[0] = 0x78; BlobExpect = 20000; CopStall = true; StallReads = 5; end = 0; e = FT8XX_Inflate(&Dev, 0x1001, Stream, 20000, &end); CopStall = false;
    CHECK(e == ERR_NONE && end == 0x1001u + 20000u && Inflated(0x1001, Stream, 20000) && BadFrames == 0, "Inflate with a slow co-processor: 20000 bytes through the command buffer"); }
  { Flush(); CopStall = true; const uint64_t t0 = NowUs; e = FT8XX_CMD_SendData(&Dev, Stream, 8000); const uint64_t spent = NowUs - t0; CopStall = false; Flush();
    CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT && spent >= 2000000u && spent < 2500000u, "SendData with a stopped co-processor: ERR__DEVICE_TIMEOUT after 2 s (%u ms)", (unsigned)(spent / 1000u)); e = FT8XX_CMD_ResetCoprocessor(&Dev); }
  //--- In an update ---
  { Flush(); memset(&Mem[0x1000], 0xEE, 4200); Stream[0] = 0x78; BlobExpect = 4084; e = FT8XX_CMD_StartUpdate(&Dev); const uint32_t w0 = Dev.Cache.WriteBufferPointer;
    const eERRORRESULT TooLong = FT8XX_Inflate(&Dev, 0x1001, Stream, 4085, NULL); const eERRORRESULT NoResult = FT8XX_Inflate(&Dev, 0x1001, Stream, 100, &end); const bool none = (Dev.Cache.WriteBufferPointer == w0);
    e = (e == ERR_NONE) ? FT8XX_Inflate(&Dev, 0x1001, Stream, 4084, NULL) : e; const bool held = (BlobLen == 0) || (Mem[0x1001] == 0xEE);
    e = (e == ERR_NONE) ? FT8XX_CMD_EndUpdate(&Dev) : e; Flush();
    CHECK(ERR_ERROR_Get(TooLong) == ERR__OUT_OF_RANGE && ERR_ERROR_Get(NoResult) == ERR__NOT_AVAILABLE && none && held && e == ERR_NONE && Inflated(0x1001, Stream, 4084) && BadFrames == 0,
          "Inflate in an update: 4084 bytes at most (4085 refused, nothing sent), no end address, executed after EndUpdate"); }
  { Flush(); CopStall = true; uint32_t fill[500]; for (int i = 0; i < 500; i++) fill[i] = FT8XX_NOP;
    e = FT8XX_CMD_SendCommands(&Dev, fill, 490); e = (e == ERR_NONE) ? FT8XX_CMD_SendCommands(&Dev, fill, 490) : e;       // 172 bytes free
    e = (e == ERR_NONE) ? FT8XX_CMD_StartUpdate(&Dev) : e; const uint32_t w0 = Dev.Cache.WriteBufferPointer;
    const eERRORRESULT NoRoom = FT8XX_Inflate(&Dev, 0x1001, Stream, 165, NULL); const eERRORRESULT NoRoomData = FT8XX_CMD_SendData(&Dev, Stream, 173); const bool none = (Dev.Cache.WriteBufferPointer == w0);
    e = (e == ERR_NONE) ? FT8XX_CMD_AbortUpdate(&Dev) : e; CopStall = false; Flush();
    CHECK(ERR_ERROR_Get(NoRoom) == ERR__NOT_ENOUGH_SPACE && ERR_ERROR_Get(NoRoomData) == ERR__NOT_ENOUGH_SPACE && none && e == ERR_NONE, "in an update with 172 bytes free: Inflate of 165 bytes and SendData of 173 bytes refused, nothing sent"); }
  //--- Parameters ---
  { Flush(); const int calls = SpiCalls; const uint32_t Ram = (Chip >= 4) ? 0x40000u : 0x100000u;
    CHECK(ERR_ERROR_Get(FT8XX_Inflate(&Dev, Ram, Stream, 4, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_Inflate(&Dev, 0, NULL, 0, &end)) == ERR__PARAMETER_ERROR && FT8XX_CMD_SendData(&Dev, Stream, 0) == ERR_NONE && SpiCalls == calls,
          "Inflate: address out of the RAM_G and end address without data refused without any access; SendData of 0 byte does nothing"); }
  //--- Errors ---
  { Flush(); Stream[0] = 0x11; BlobExpect = 100; end = 0x55; e = FT8XX_Inflate(&Dev, 0x1001, Stream, 100, &end); const bool cop = (ERR_ERROR_Get(e) == ERR__COPROCESSOR_ERROR) && (end == 0x55);
    Stream[0] = 0x78; BlobExpect = 8; e = FT8XX_Inflate(&Dev, 0x2000, Stream, 8, &end);
    CHECK(cop && e == ERR_NONE && end == 0x2008u, "data that is not a zlib stream: ERR__COPROCESSOR_ERROR, the next decompression works"); }
  { Flush(); Stream[0] = 0x78; BlobExpect = 1000; e = FT8XX_Inflate(&Dev, 0x2000, Stream, 400, NULL); const uint32_t r0 = CopResets;
    e = (e == ERR_NONE) ? FT8XX_CMD_ResetCoprocessor(&Dev) : e; uint32_t id = 0;
    const eERRORRESULT e2 = FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &id);
    CHECK(e == ERR_NONE && CopResets == r0 + 1 && BlobLeft == 0 && e2 == ERR_NONE && id == 0x7C && Rd32(A_REG_CMD_WRITE) == Dev.Cache.WriteBufferPointer && BadFrames == 0, "data cut short: ResetCoprocessor() stops the decompression, the next commands work"); }
  { Flush(); Stream[0] = 0x78; BlobExpect = 1000; end = 0; const uint32_t r0 = CopResets; e = FT8XX_Inflate(&Dev, 0x2000, Stream, 400, &end); uint32_t id = 0;
    const bool seen = (ERR_ERROR_Get(e) == ERR__BAD_DATA) && (CopResets == r0 + 1) && (BlobLeft == 0);
    e = FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &id);
    CHECK(seen && e == ERR_NONE && id == 0x7C && BadFrames == 0, "data cut short with the end address asked: ERR__BAD_DATA, the co-processor is reset"); }
  { Flush(); uint32_t t = FT8XX_TAG(1); e = FT8XX_CMD_StartUpdate(&Dev); e = (e == ERR_NONE) ? FT8XX_CMD_SendCommands(&Dev, &t, 1) : e; ResetLogs(); e = (e == ERR_NONE) ? FT8XX_CMD_ResetCoprocessor(&Dev) : e;
    CHECK(e == ERR_NONE && Dev.Cache.UpdateCount == 0 && Dev.Cache.WriteBufferPointer == 0 && Dev.Cache.ReadBufferPointer == 0 && DlCount == 0 && BadFrames == 0, "ResetCoprocessor() in an update: the update is abandoned, the pointers are at 0"); }
#ifdef CHECK_NULL_PARAM
  CHECK(ERR_ERROR_Get(FT8XX_Inflate(NULL, 0, Stream, 1, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_Inflate(&Dev, 0, NULL, 1, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_CMD_SendData(NULL, Stream, 1)) == ERR__PARAMETER_ERROR
     && ERR_ERROR_Get(FT8XX_CMD_SendData(&Dev, NULL, 1)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_CMD_ResetCoprocessor(NULL)) == ERR__PARAMETER_ERROR, "Inflate, SendData, ResetCoprocessor: NULL pointers refused");
#endif
  //--- With DMA ---
  DmaStart(true);
  { Stream[0] = 0x78; BlobExpect = 100; e = FT8XX_CMD_SendCommandsWithDMA(&Dev, DmaCmds, 10);
    CHECK(ERR_ERROR_Get(e) == Busy && ERR_ERROR_Get(FT8XX_Inflate(&Dev, 0x2000, Stream, 100, NULL)) == Busy && ERR_ERROR_Get(FT8XX_CMD_SendData(&Dev, Stream, 8)) == Busy && ERR_ERROR_Get(FT8XX_CMD_ResetCoprocessor(&Dev)) == Busy && DmaIntrusions == 0, "transfer in progress: busy, nothing is sent");
    DmaResult = ERR_NONE; end = 0; e = FT8XX_Inflate(&Dev, 0x2000, Stream, 100, &end); CHECK(e == ERR_NONE && end == 0x2064u && BadFrames == 0, "Inflate right after the end of the transfer"); }
}

static void TestVideo(void)
{
  eERRORRESULT e; uint32_t v;
  StreamFill();
  DmaStart(false);
  { const uint32_t w0 = Rd32(A_REG_CMD_WRITE); BlobExpect = 10002; ResetLogs(); e = FT8XX_PlayVideo(&Dev, (setFT8XX_PlayvideoOptParam)(FT8XX_PLAYVIDEO_OPT_NOTEAR | FT8XX_PLAYVIDEO_OPT_SOUND), Stream, 10002); Flush();
    const int i = FindCop(0x3A, 0);
    CHECK(e == ERR_NONE && i >= 0 && CopLog[i].a[0] == (4u | 32u) && BlobLen == 10002 && memcmp(Blob, Stream, 10002) == 0 && BlobBadPad == 0 && Rd32(A_REG_CMD_WRITE) == ((w0 + 8u + 10004u) & 4095u) && BadFrames == 0, "PlayVideo through the command buffer: CMD_PLAYVIDEO(options) and 10002 bytes padded"); }
  { Flush(); BlobExpect = 9001; e = FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_FULLSCREEN, NULL, 0); e = (e == ERR_NONE) ? FT8XX_CMD_SendData(&Dev, Stream, 6000) : e; e = (e == ERR_NONE) ? FT8XX_CMD_SendData(&Dev, &Stream[6000], 3001) : e; Flush();
    CHECK(e == ERR_NONE && BlobLen == 9001 && memcmp(Blob, Stream, 9001) == 0 && Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE), "PlayVideo then FT8XX_CMD_SendData() by parts"); }
  { Flush(); const uint32_t w0 = Rd32(A_REG_CMD_WRITE); CHECK(ERR_ERROR_Get(FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_MEDIAFIFO, Stream, 100)) == ERR__OUT_OF_MEMORY && ERR_ERROR_Get(FT8XX_VideoStart(&Dev, false)) == ERR__OUT_OF_MEMORY
      && ERR_ERROR_Get(FT8XX_VideoFrame(&Dev, 0, 0x100, NULL)) == ERR__OUT_OF_MEMORY && ERR_ERROR_Get(FT8XX_RAMG_GetFreeSpace(&Dev, &v)) == ERR__OUT_OF_MEMORY && Rd32(A_REG_CMD_WRITE) == w0, "without media FIFO: the functions that need it are refused, nothing is sent"); }

  //--- Through the media FIFO ---
  { const uint32_t Fifos[] = { 8, 1000, 1024, 0x1800 }; int Bad = 0;
    for (size_t k = 0; k < sizeof Fifos / sizeof Fifos[0]; k++)
    {
      Flush(); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, Fifos[k]); const uint32_t n = (Fifos[k] == 8) ? 101 : 20001; BlobExpect = n;
      e = (e == ERR_NONE) ? FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_MEDIAFIFO, Stream, n) : e; Flush();
      if ((e != ERR_NONE) || (BlobLen != n) || (memcmp(Blob, Stream, n) != 0) || VidActive || (Rd32(A_REG_CMD_READ) != Rd32(A_REG_CMD_WRITE))) ++Bad;
    }
    CHECK(Bad == 0 && BadFrames == 0, "PlayVideo through media FIFOs of 8, 1000, 1024 and 6144 bytes (%d wrong)", Bad); }
  { Flush(); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1000); BlobExpect = 5000; ResetLogs(); const uint32_t w0 = Rd32(A_REG_CMD_WRITE);
    e = (e == ERR_NONE) ? FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_MEDIAFIFO, Stream, 600) : e; const bool queued = (Rd32(A_REG_CMD_WRITE) == ((w0 + 20u) & 4095u)) && (Rd32(A_REG_CMD_READ) == ((w0 + 8u) & 4095u));
    const eERRORRESULT Busy = FT8XX_CMD_WaitEndGPUprocessTimeout(&Dev, 100);
    e = (e == ERR_NONE) ? FT8XX_RAMG_SendData(&Dev, &Stream[600], 400) : e; for (int k = 1; (k < 12) && (e == ERR_NONE); k++) e = FT8XX_RAMG_SendData(&Dev, &Stream[k * 400 + 200], 400); // 5000 bytes in all
    e = (e == ERR_NONE) ? FT8XX_CMD_WaitEndGPUprocess(&Dev) : e;
    CHECK(queued && ERR_ERROR_Get(Busy) == ERR__DEVICE_TIMEOUT && e == ERR_NONE && BlobLen == 5000 && FindCop(0x19, 0) >= 0 && BadFrames == 0, "media FIFO: the video command is freed at once, the read queued behind it makes the wait end with the video"); }
  { Flush(); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1000); BlobExpect = 20000; VidFaultAt = 3000; ResetLogs(); const uint32_t r0 = CopResets;
    e = (e == ERR_NONE) ? FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_MEDIAFIFO, Stream, 20000) : e; VidFaultAt = 0;
    CHECK(ERR_ERROR_Get(e) == ERR__COPROCESSOR_ERROR && CopResets == r0 + 1 && Rd32(A_REG_CMD_READ) != 0xFFFu, "video in error: ERR__COPROCESSOR_ERROR, not a timeout of the FIFO");
    BlobExpect = 5000; e = FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_MEDIAFIFO, Stream, 5000); Flush();
    CHECK(e == ERR_NONE && FifoSize == 1000 && BlobLen == 5000 && memcmp(Blob, Stream, 5000) == 0, "after the error the media FIFO is configured again: the next video plays"); }
  { Flush(); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1000); BlobExpect = 5000; e = (e == ERR_NONE) ? FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_MEDIAFIFO, Stream, 800) : e;
    const bool playing = VidActive; e = (e == ERR_NONE) ? FT8XX_CMD_ResetCoprocessor(&Dev) : e; uint32_t id = 0; const eERRORRESULT e2 = FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &id);
    CHECK(playing && e == ERR_NONE && !VidActive && FifoSize == 1000 && Dev.RAM_G_FIFO.RAMG_WriteBufferPointer == 0 && e2 == ERR_NONE && id == 0x7C, "ResetCoprocessor() stops a video and configures the media FIFO again"); }

  //--- Free space of the media FIFO, pointers wrapped, sizes that are not powers of 2 ---
  { Flush(); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1000); uint32_t f0 = 0, f1 = 0, f2 = 0, f3 = 0;
    e = (e == ERR_NONE) ? FT8XX_RAMG_GetFreeSpace(&Dev, &f0) : e;
    Dev.RAM_G_FIFO.RAMG_WriteBufferPointer = 0; Wr32(A_REG_FIFO_RD, 100); e = (e == ERR_NONE) ? FT8XX_RAMG_GetFreeSpace(&Dev, &f1) : e;    // Write 0, read 100: 900 bytes to read
    Dev.RAM_G_FIFO.RAMG_WriteBufferPointer = 600; Wr32(A_REG_FIFO_RD, 100); e = (e == ERR_NONE) ? FT8XX_RAMG_GetFreeSpace(&Dev, &f2) : e;
    Dev.RAM_G_FIFO.RAMG_WriteBufferPointer = 96; Wr32(A_REG_FIFO_RD, 100); e = (e == ERR_NONE) ? FT8XX_RAMG_GetFreeSpace(&Dev, &f3) : e;   // Full
    CHECK(e == ERR_NONE && f0 == 996 && f1 == 96 && f2 == 496 && f3 == 0, "GetFreeSpace of a FIFO of 1000 bytes: 996 empty, 96, 496, 0 full (%u %u %u %u)", (unsigned)f0, (unsigned)f1, (unsigned)f2, (unsigned)f3); }
  { Flush(); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1000); uint8_t big[1000]; for (int i = 0; i < 1000; i++) big[i] = (uint8_t)i;
    e = (e == ERR_NONE) ? FT8XX_RAMG_SendData(&Dev, big, 900) : e; Wr32(A_REG_FIFO_RD, 900); e = (e == ERR_NONE) ? FT8XX_RAMG_SendData(&Dev, big, 200) : e; Wr32(A_REG_FIFO_RD, 900); // Write wrapped to 100, 200 bytes to read
    uint8_t kept[200]; memcpy(kept, &Mem[FifoBase + 900], 100); const eERRORRESULT Over = FT8XX_RAMG_SendData(&Dev, big, 900);
    CHECK(e == ERR_NONE && ERR_ERROR_Get(Over) == ERR__DEVICE_TIMEOUT && memcmp(&Mem[FifoBase + 900], kept, 100) == 0 && Rd32(A_REG_FIFO_WR) == 100, "after the wrap of a FIFO of 1000 bytes: data not yet read is not overwritten"); }

  //--- Frame by frame ---
  { Flush(); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1024); VidHeaderBytes = 16; VidFrameBytes = 200; VidFramesLeft = 5; ResetLogs();
    e = (e == ERR_NONE) ? FT8XX_RAMG_SendData(&Dev, Stream, 16) : e; e = (e == ERR_NONE) ? FT8XX_VideoStart(&Dev, true) : e;
    int Bad = 0, Frames = 0; bool more = true;
    while ((e == ERR_NONE) && more && (Frames < 10))
    {
      e = FT8XX_RAMG_SendData(&Dev, &Stream[16 + 200 * Frames], 200);
      e = (e == ERR_NONE) ? FT8XX_VideoFrame(&Dev, 0x4000u + 0x200u * (uint32_t)Frames, 0x3FFCu, &more) : e;
      if (memcmp(&Mem[0x4000 + 0x200 * Frames], &Stream[16 + 200 * Frames], 200) != 0) ++Bad;
      ++Frames;
    }
    const int i = FindCop(0x40, 0), j = FindCop(0x41, 0);
    CHECK(e == ERR_NONE && Frames == 5 && !more && Bad == 0 && i >= 0 && j > i && CopLog[j].a[0] == 0x4000 && CopLog[j].a[1] == 0x3FFC && BadFrames == 0, "VideoStart then VideoFrame: 5 frames, the picture at the address, false at the last one (%d frames, %d wrong)", Frames, Bad); }
  { Flush(); VidFramesLeft = 2; Wr32(0x3FFCu, 0x55u); e = FT8XX_VideoFrame(&Dev, 0x4000, 0x3FFC, NULL); const bool waiting = VidActive && (Rd32(0x3FFCu) == 0x55u);
    e = (e == ERR_NONE) ? FT8XX_RAMG_SendData(&Dev, Stream, 200) : e; Flush();
    CHECK(waiting && e == ERR_NONE && Rd32(0x3FFCu) == 0x500u && memcmp(&Mem[0x4000], Stream, 200) == 0, "VideoFrame without wait: the function returns, the frame is decoded when its data arrives"); }
  { Flush(); VidHeaderBytes = 16; e = FT8XX_VideoStart(&Dev, false); const bool waiting = VidActive; e = (e == ERR_NONE) ? FT8XX_RAMG_SendData(&Dev, Stream, 16) : e; Flush();
    CHECK(waiting && e == ERR_NONE && !VidActive, "VideoStart without wait"); }
  //--- Parameters, update ---
  { Flush(); bool more; e = FT8XX_CMD_StartUpdate(&Dev); const uint32_t w0 = Dev.Cache.WriteBufferPointer;
    const bool refused = ERR_ERROR_Get(FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_NOTEAR, Stream, 8)) == ERR__NOT_AVAILABLE && ERR_ERROR_Get(FT8XX_VideoFrame(&Dev, 0, 0x100, &more)) == ERR__NOT_AVAILABLE && ERR_ERROR_Get(FT8XX_RAMG_GetFreeSpace(&Dev, &v)) == ERR__NOT_AVAILABLE;
    CHECK(refused && Dev.Cache.WriteBufferPointer == w0, "in an update: PlayVideo, VideoFrame with a result and GetFreeSpace are not available, nothing is sent"); e = FT8XX_CMD_AbortUpdate(&Dev); }
  { Flush(); const uint32_t w0 = Rd32(A_REG_CMD_WRITE); CHECK(ERR_ERROR_Get(FT8XX_VideoFrame(&Dev, 0, 0x102, NULL)) == ERR__ADDRESS_ALIGNMENT && ERR_ERROR_Get(FT8XX_VideoFrame(&Dev, 0x100000u, 0x100, NULL)) == ERR__PARAMETER_ERROR
      && ERR_ERROR_Get(FT8XX_VideoFrame(&Dev, 0, 0x100000u, NULL)) == ERR__PARAMETER_ERROR && Rd32(A_REG_CMD_WRITE) == w0, "VideoFrame: result not aligned and addresses out of the RAM_G refused"); }
#ifdef CHECK_NULL_PARAM
  CHECK(ERR_ERROR_Get(FT8XX_PlayVideo(NULL, FT8XX_PLAYVIDEO_OPT_NOTEAR, Stream, 1)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_NOTEAR, NULL, 1)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_VideoStart(NULL, false)) == ERR__PARAMETER_ERROR
     && ERR_ERROR_Get(FT8XX_VideoFrame(NULL, 0, 0, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_RAMG_GetFreeSpace(&Dev, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_RAMG_GetFreeSpace(NULL, &v)) == ERR__PARAMETER_ERROR, "video functions: NULL pointers refused");
#endif
}

//=============================================================================
// The other commands of the co-processor
//=============================================================================
static bool Logged(uint32_t cmd, int count, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3)  // The first command of this code and its parameters
{
  const int i = FindCop(cmd, 0);
  const uint32_t a[4] = { a0, a1, a2, a3 };
  if (i < 0) return false;
  for (int k = 0; k < count; k++) if (CopLog[i].a[k] != a[k]) return false;
  return true;
}

static void TestOtherCommands(void)
{
  eERRORRESULT e;
  DmaStart(false);

  //--- Fonts, bitmap ---
  { ResetLogs(); e = FT8XX_SetFont(&Dev, 7, 0x1000); e = (e == ERR_NONE) ? FT8XX_SetFont2(&Dev, 8, 0x2000, 32) : e; e = (e == ERR_NONE) ? FT8XX_SetBitmap(&Dev, 0x3000, FT8XX_BMP_FORMAT_RGB565, 320, 240) : e; Flush();
    CHECK(e == ERR_NONE && Logged(0x2B, 2, 7, 0x1000, 0, 0) && Logged(0x3B, 3, 8, 0x2000, 32, 0) && Logged(0x43, 3, 0x3000, 7u | (320u << 16), 240u, 0), "SetFont, SetFont2, SetBitmap: CMD_SETFONT(handle, ptr), SETFONT2(handle, ptr, first), SETBITMAP(addr, format | width, height)"); }
  { const uint32_t w0 = Rd32(A_REG_CMD_WRITE);
    CHECK(ERR_ERROR_Get(FT8XX_SetFont(&Dev, 32, 0x1000)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_SetFont(&Dev, 1, 0x1002)) == ERR__ADDRESS_ALIGNMENT && ERR_ERROR_Get(FT8XX_SetFont(&Dev, 1, 0x100000u)) == ERR__PARAMETER_ERROR
          && ERR_ERROR_Get(FT8XX_SetFont2(&Dev, 32, 0x1000, 0)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_SetFont2(&Dev, 1, 0x1001, 0)) == ERR__ADDRESS_ALIGNMENT && ERR_ERROR_Get(FT8XX_SetBitmap(&Dev, 0x100000u, FT8XX_BMP_FORMAT_L8, 1, 1)) == ERR__PARAMETER_ERROR && Rd32(A_REG_CMD_WRITE) == w0,
          "fonts and bitmap: wrong handle, alignment and address refused, nothing sent");
    CHECK(sizeof(FT8XX_FontMetrics) == 148, "font metrics block of 148 bytes"); }

  //--- Screensaver, sketch, stop ---
  { ResetLogs(); e = FT8XX_StartScreensaver(&Dev); e = (e == ERR_NONE) ? FT8XX_StartSketch(&Dev, -5, 10, 480, 272, 0x4000, FT8XX_BMP_FORMAT_L1) : e;
    e = (e == ERR_NONE) ? FT8XX_StartCSketch(&Dev, 1, 2, 3, 4, 0x5000, FT8XX_BMP_FORMAT_L8, 500) : e; e = (e == ERR_NONE) ? FT8XX_StopProcess(&Dev) : e; Flush();
    CHECK(e == ERR_NONE && FindCop(0x2F, 0) >= 0 && FindCop(0x17, 0) >= 0 && Logged(0x30, 4, 0xFFFBu | (10u << 16), 480u | (272u << 16), 0x4000, 1) && Logged(0x35, 4, 1u | (2u << 16), 3u | (4u << 16), 0x5000, (uint32_t)FT8XX_BMP_FORMAT_L8 | (500u << 16)),
          "Screensaver, Sketch (x, y, w, h on 16 bits, ptr, format), CSketch (format and frequency), Stop"); }
  { const uint32_t w0 = Rd32(A_REG_CMD_WRITE);
    CHECK(ERR_ERROR_Get(FT8XX_StartSketch(&Dev, 0, 0, 10, 10, 0, FT8XX_BMP_FORMAT_RGB565)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_StartSketch(&Dev, 0, 0, 0, 10, 0, FT8XX_BMP_FORMAT_L8)) == ERR__PARAMETER_ERROR
          && ERR_ERROR_Get(FT8XX_StartSketch(&Dev, 0, 0, 10, 10, 0x100000u, FT8XX_BMP_FORMAT_L8)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_StartCSketch(&Dev, 0, 0, 10, 0, 0, FT8XX_BMP_FORMAT_L8, 0)) == ERR__PARAMETER_ERROR && Rd32(A_REG_CMD_WRITE) == w0,
          "Sketch: format other than L1 or L8, empty area and address out of the RAM_G refused"); }
#ifdef FT8XX_USE_WIDGETS
  { ResetLogs(); e = FT8XX_SetBase(&Dev, 16); e = (e == ERR_NONE) ? FT8XX_SetScratch(&Dev, 31) : e; Flush();
    CHECK(e == ERR_NONE && Logged(0x38, 1, 16, 0, 0, 0) && Logged(0x3C, 1, 31, 0, 0, 0) && ERR_ERROR_Get(FT8XX_SetBase(&Dev, 1)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_SetBase(&Dev, 37)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_SetScratch(&Dev, 32)) == ERR__PARAMETER_ERROR,
          "SetBase (2 to 36) and SetScratch (0 to 31)"); }
  { int Bad = 0;                                                             // The 6 results at every position around the end of the command buffer
    for (uint32_t pos = 4064; pos <= 4100; pos += 4)
    {
      const uint32_t nop = FT8XX_NOP; Flush(); for (int g = 0; g < 1100 && Dev.Cache.WriteBufferPointer != (pos & 4095u); g++) (void)FT8XX_CMD_SendCommands(&Dev, &nop, 1); Flush(); Wr32(A_REG_CMD_DL, 0);
      int32_t m[6] = { 0 };
      if ((FT8XX_GetMatrix(&Dev, m) != ERR_NONE) || (m[0] != 0x100) || (m[1] != 0x200) || (m[2] != -256) || (m[3] != 0x400) || (m[4] != 0x500) || (m[5] != 0x600)) ++Bad;
    }
    int32_t m[6]; e = FT8XX_CMD_StartUpdate(&Dev); const bool refused = (ERR_ERROR_Get(FT8XX_GetMatrix(&Dev, m)) == ERR__NOT_AVAILABLE); e = FT8XX_CMD_AbortUpdate(&Dev);
    CHECK(Bad == 0 && refused && BadFrames == 0, "GetMatrix: the 6 coefficients, also after the wrap of the command buffer, not in an update (%d wrong)", Bad); }
#endif

  //--- Cold start ---
  { Flush(); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1000); Dev.RAM_G_FIFO.RAMG_WriteBufferPointer = 400; ResetLogs(); e = (e == ERR_NONE) ? FT8XX_ColdStart(&Dev) : e; Flush();
    CHECK(e == ERR_NONE && FindCop(0x32, 0) >= 0 && FindCop(0x39, 0) > FindCop(0x32, 0) && FifoSize == 1000 && Dev.RAM_G_FIFO.RAMG_WriteBufferPointer == 0, "ColdStart: CMD_COLDSTART then the media FIFO configured again"); }

  //--- Logo ---
  { Flush(); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1024); Dev.RAM_G_FIFO.RAMG_WriteBufferPointer = 100; ResetLogs(); const uint64_t t0 = NowUs; e = (e == ERR_NONE) ? FT8XX_PlayLogo(&Dev) : e;
    const uint64_t spent = NowUs - t0; uint32_t id = 0; const eERRORRESULT e2 = FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &id);
    CHECK(e == ERR_NONE && FindCop(0x31, 0) >= 0 && LogoAccess == 0 && spent >= 2500000u && FifoSize == 1024 && Dev.RAM_G_FIFO.RAMG_WriteBufferPointer == 0 && e2 == ERR_NONE && id == 0x7C && Rd32(A_REG_CMD_WRITE) == Dev.Cache.WriteBufferPointer && BadFrames == 0,
          "PlayLogo: no access during 2.5 s (%d), pointers back to 0, media FIFO configured again, the next commands work", LogoAccess); }

  //--- Snapshot of the screen ---
  { Flush(); Wr32(0x302070u, 2); Wr32(0x3F000u, 0); ResetLogs(); e = FT8XX_SnapshotScreen(&Dev, 0x3F000u);
    CHECK(e == ERR_NONE && Logged(0x1F, 1, 0x3F000u, 0, 0, 0) && SnapPclk == 0 && Mem[0x302070] == 2 && Rd32(0x3F000u) == 0xCAFE1234u, "SnapshotScreen: the pixel clock stopped during CMD_SNAPSHOT, then restored"); }
  { Flush(); CopFail = true; e = FT8XX_SnapshotScreen(&Dev, 0); CHECK(ERR_ERROR_Get(e) == ERR__COPROCESSOR_ERROR && Mem[0x302070] == 2, "SnapshotScreen in error: the pixel clock is restored");
    CHECK(ERR_ERROR_Get(FT8XX_SnapshotScreen(&Dev, 2)) == ERR__ADDRESS_ALIGNMENT && ERR_ERROR_Get(FT8XX_SnapshotScreen(&Dev, 0x100000u - 4u)) == ERR__OUT_OF_RANGE && Mem[0x302070] == 2, "SnapshotScreen: alignment and a picture that does not fit refused"); }

  //--- Calibration by the chip ---
  { Flush(); bool ok = false; CalibResult = 0xFFFFFFFFu; e = FT8XX_TOUCH_CalibrateByChip(&Dev, 10000, &ok); const bool first = (e == ERR_NONE) && ok;
    CalibResult = 0; e = FT8XX_TOUCH_CalibrateByChip(&Dev, 10000, &ok); CHECK(first && e == ERR_NONE && !ok && BadFrames == 0, "CalibrateByChip: success and failure of the chip"); }
  { Flush(); bool ok = false; CalibStall = true; const uint32_t r0 = CopResets; const uint64_t t0 = NowUs; e = FT8XX_TOUCH_CalibrateByChip(&Dev, 3000, &ok); const uint64_t spent = NowUs - t0; CalibStall = false; uint32_t id = 0;
    const eERRORRESULT e2 = FT8XX_RegRead(&Dev, RegFT8XX_REG_ID, &id);
    CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT && spent >= 3000000u && CopResets == r0 + 1 && e2 == ERR_NONE && id == 0x7C, "CalibrateByChip without touch: ERR__DEVICE_TIMEOUT after the given time, the co-processor reset"); }

#ifdef CHECK_NULL_PARAM
  { bool ok;
    CHECK(ERR_ERROR_Get(FT8XX_ColdStart(NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_PlayLogo(NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_SetFont(NULL, 0, 0)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_SetBitmap(NULL, 0, FT8XX_BMP_FORMAT_L8, 1, 1)) == ERR__PARAMETER_ERROR
          && ERR_ERROR_Get(FT8XX_TOUCH_CalibrateByChip(&Dev, 1, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_TOUCH_CalibrateByChip(NULL, 1, &ok)) == ERR__PARAMETER_ERROR, "other commands: NULL pointers refused"); }
#endif

  //--- Media FIFO with DMA ---
  StreamFill();
  { uint32_t sent = 99; DmaStart(true); CHECK(ERR_ERROR_Get(FT8XX_RAMG_SendDataWithDMA(&Dev, Stream, 100, &sent)) == ERR__OUT_OF_MEMORY && sent == 0, "SendDataWithDMA without media FIFO: refused"); }
  { uint32_t sent = 0; DmaStart(true); DmaMode = false; e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1000); DmaMode = true; ResetLogs();
    e = (e == ERR_NONE) ? FT8XX_RAMG_SendDataWithDMA(&Dev, Stream, 701, &sent) : e;
    const bool started = (ERR_ERROR_Get(e) == ERR__SPI_BUSY) && (sent == 700) && (Rd32(A_REG_FIFO_WR) == 0) && (Dev.RAM_G_FIFO.RAMG_WriteBufferPointer == 0);
    uint32_t other = 5; const eERRORRESULT Second = FT8XX_RAMG_SendDataWithDMA(&Dev, Stream, 8, &other);
    DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev);
    CHECK(started && ERR_ERROR_Get(Second) == ERR__SPI_OTHER_BUSY && other == 0 && e == ERR_NONE && Rd32(A_REG_FIFO_WR) == 700 && Dev.RAM_G_FIFO.RAMG_WriteBufferPointer == 700 && memcmp(&Mem[FifoBase], Stream, 700) == 0 && DmaIntrusions == 0 && BadFrames == 0,
          "SendDataWithDMA: 700 of 701 bytes, the write pointer moves only at the end of the transfer; another one is refused meanwhile (%u)", (unsigned)sent);
    //--- Room before the end of the FIFO, then wrap, then tail ---
    Wr32(A_REG_FIFO_RD, 700); sent = 0; e = FT8XX_RAMG_SendDataWithDMA(&Dev, &Stream[700], 400, &sent); const uint32_t s1 = sent; DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev);
    const uint32_t w1 = Rd32(A_REG_FIFO_WR); e = FT8XX_RAMG_SendDataWithDMA(&Dev, &Stream[1000], 100, &sent); const uint32_t s2 = sent; DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev);
    e = (e == ERR_NONE) ? FT8XX_RAMG_SendDataWithDMA(&Dev, &Stream[1100], 3, &sent) : e; const uint32_t s3 = sent;
    if (ERR_ERROR_Get(e) == ERR__SPI_BUSY) { DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev); }
    CHECK(e == ERR_NONE && s1 == 300 && w1 == 0 && s2 == 100 && s3 == 3 && Rd32(A_REG_FIFO_WR) == 104 && memcmp(&Mem[FifoBase + 700], &Stream[700], 300) == 0 && memcmp(&Mem[FifoBase], &Stream[1000], 100) == 0 && memcmp(&Mem[FifoBase + 100], &Stream[1100], 3) == 0 && BadFrames == 0,
          "SendDataWithDMA: up to the end of the FIFO (300), then from its start, then the last 3 bytes (%u %u %u, pointer %u)", (unsigned)s1, (unsigned)s2, (unsigned)s3, (unsigned)Rd32(A_REG_FIFO_WR));
    //--- Full FIFO ---
    Wr32(A_REG_FIFO_RD, 108); sent = 7; e = FT8XX_RAMG_SendDataWithDMA(&Dev, Stream, 100, &sent); CHECK(e == ERR_NONE && sent == 0 && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig), "SendDataWithDMA with a full FIFO: nothing taken, no transfer");
    //--- Failed and refused transfers ---
    Wr32(A_REG_FIFO_RD, 104); const uint32_t w0 = Rd32(A_REG_FIFO_WR); e = FT8XX_RAMG_SendDataWithDMA(&Dev, Stream, 100, &sent); DmaResult = ERR__BAD_DATA; e = FT8XX_CheckDMA(&Dev);
    const bool failed = (ERR_ERROR_Get(e) == ERR__BAD_DATA) && (Rd32(A_REG_FIFO_WR) == w0) && (Dev.RAM_G_FIFO.RAMG_WriteBufferPointer == w0);
    DmaResult = ERR_NONE; DmaStartError = ERR__SPI_OTHER_BUSY; e = FT8XX_RAMG_SendDataWithDMA(&Dev, Stream, 100, &sent);
    CHECK(failed && ERR_ERROR_Get(e) == ERR__SPI_OTHER_BUSY && sent == 0 && FrameLen == 0 && Rd32(A_REG_FIFO_WR) == w0, "failed and refused transfers: the write pointer does not move");
    e = FT8XX_CMD_StartUpdate(&Dev); CHECK(ERR_ERROR_Get(FT8XX_RAMG_SendDataWithDMA(&Dev, Stream, 8, &sent)) == ERR__NOT_AVAILABLE, "not available in an update"); e = FT8XX_CMD_AbortUpdate(&Dev); }
  { DmaStart(true); DmaMode = false; e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1024); StreamFill(); BlobExpect = 20001; e = (e == ERR_NONE) ? FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_MEDIAFIFO, NULL, 0) : e; DmaMode = true;
    uint32_t done = 0, sent = 0; int turns = 0;
    while ((done < 20001) && (turns++ < 2000))
    {
      e = FT8XX_RAMG_SendDataWithDMA(&Dev, &Stream[done], 20001 - done, &sent); done += sent;
      if (ERR_ERROR_Get(e) == ERR__SPI_BUSY) { DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev); }
      if (e != ERR_NONE) break;
    }
    DmaMode = false; e = (e == ERR_NONE) ? FT8XX_CMD_WaitEndGPUprocess(&Dev) : e;
    CHECK(e == ERR_NONE && done == 20001 && BlobLen == 20001 && memcmp(Blob, Stream, 20001) == 0 && BadFrames == 0, "a video of 20001 bytes fed through a FIFO of 1024 bytes with DMA transfers (%d turns)", turns); }

  //--- Display presets ---
  { const FT8XX_DisplayConfig P[] = { FT8XX_DISPLAY_WQVGA_480x272, FT8XX_DISPLAY_QVGA_320x240, FT8XX_DISPLAY_RIVERDI_RVT50_800x480, FT8XX_DISPLAY_RIVERDI_RVT70_800x480, FT8XX_DISPLAY_HAOYU_HY50HD_800x480,
      FT8XX_DISPLAY_GLYN_ET07_800x480, FT8XX_DISPLAY_CRYSTALFONTZ_035_320x240, FT8XX_DISPLAY_CRYSTALFONTZ_024_240x320, FT8XX_DISPLAY_CRYSTALFONTZ_030C_240x400,
      FT8XX_DISPLAY_CRYSTALFONTZ_039_480x128, FT8XX_DISPLAY_MATRIXORBITAL_29_320x102 };
    int Bad = 0;
    for (size_t i = 0; i < sizeof P / sizeof P[0]; i++)
      if ((P[i].Hoffset + P[i].Hsize > P[i].Hcycle) || (P[i].Voffset + P[i].Vsize > P[i].Vcycle) || (P[i].Hsync0 >= P[i].Hsync1) || (P[i].Vsync0 >= P[i].Vsync1) || (P[i].PCLKdiv < 2) || (P[i].Hsize > 800) || (P[i].Vsize > 600) || !P[i].EnableDither || (P[i].ScreenRotation != FT8XX_ROTATE_LANDSCAPE)) ++Bad;
    CHECK(Bad == 0 && P[2].Hcycle == 928 && P[2].Hoffset == 46 && P[2].Voffset == 22 && P[2].PCLKdiv == 2 && P[2].Hsize == 800 && P[2].Vsize == 480, "display presets: visible area and syncs inside the cycles (%d wrong), RVT50 as in the examples", Bad); }
}

static int CbCount; static FT8XX* CbDev;
static void CopErrorCb(FT8XX* d) { ++CbCount; CbDev = d; }

int main(void)
{
  eERRORRESULT e;

  //-------------------------------------------------------------------------
  printf("[encodings of the programmer guide]\n");
  CHECK(FT8XX_DLSTART == 0xFFFFFF00u && FT8XX_SWAP_DISPLAY_LIST == 0xFFFFFF01u && FT8XX_END_DISPLAY_LIST == 0x00000000u && FT8XX_END == 0x21000000u, "DLSTART, SWAP, DISPLAY (end of the display list is the DISPLAY command 0) and END");
  CHECK(FT8XX_COLOR_RGB(1, 2, 3) == 0x04010203u && FT8XX_CLEAR_COLOR_RGB(0x12, 0x34, 0x56) == 0x02123456u && FT8XX_CLEAR(1, 0, 1) == 0x26000005u && FT8XX_POINT_SIZE(0x123) == 0x0D000123u && FT8XX_LINE_WIDTH(0xABC) == 0x0E000ABCu, "COLOR_RGB, CLEAR_COLOR_RGB, CLEAR, POINT_SIZE, LINE_WIDTH");
  CHECK(FT8XX_BEGIN(FT8XX_PRIM_OP_LINE_STRIP) == 0x1F000004u && FT8XX_BITMAP_HANDLE(7) == 0x05000007u && FT8XX_CELL(0x55) == 0x06000055u && FT8XX_BITMAP_SOURCE(0x12345) == 0x01012345u, "BEGIN, BITMAP_HANDLE, CELL, BITMAP_SOURCE");
  CHECK(FT8XX_BITMAP_LAYOUT(FT8XX_BMP_FORMAT_RGB565, 0x155, 0x0AA) == (0x07000000u | (7u << 19) | (0x155u << 9) | 0x0AAu) && FT8XX_BITMAP_LAYOUT_H(2, 1) == 0x28000009u && FT8XX_BITMAP_SIZE_H(3, 1) == 0x2900000Du, "BITMAP_LAYOUT, _H (width/height high bits) and BITMAP_SIZE_H");
  CHECK(FT8XX_BITMAP_SIZE(1, 1, 0, 0x1AB, 0x0CD) == (0x08000000u | (1u << 20) | (1u << 19) | (0x1ABu << 9) | 0x0CDu), "BITMAP_SIZE: filter bit 20, wrapx bit 19, wrapy bit 18, width 17:9, height 8:0");
  CHECK(FT8XX_BLEND_FUNC(4, 5) == 0x0B000025u && FT8XX_STENCIL_FUNC(7, 0x12, 0x34) == 0x0A071234u && FT8XX_STENCIL_OP(3, 2) == 0x0C00001Au && FT8XX_COLOR_MASK(1, 0, 1, 1) == 0x2000000Bu && FT8XX_SCISSOR_SIZE(800, 480) == (0x1C000000u | (800u << 12) | 480u) && FT8XX_SCISSOR_XY(100, 200) == (0x1B000000u | (100u << 11) | 200u), "BLEND_FUNC, STENCIL_FUNC, STENCIL_OP, COLOR_MASK, SCISSOR_SIZE, SCISSOR_XY (12/11 bits fields)");
  CHECK(FT8XX_VERTEX2II(0x1FF, 0x100, 31, 127) == V2II(0x1FF, 0x100, 31, 127) && FT8XX_VERTEX2F(-16, 16) == ((1u << 30) | (0x7FF0u << 15) | 16u) && FT8XX_VERTEX_FORMAT(3) == 0x27000003u && FT8XX_VERTEX2F_PX(800, 480) == V2F_PX(800, 480), "VERTEX2II, VERTEX2F and the vertex in pixels (1/16 pixel format)");
  CHECK(FT8XX_VERTEX2F_PX(-1, 3) == V2F_PX(-1, 3) && FT8XX_VERTEX2F_PX(1023, -1024) == ((1u << 30) | (0x3FF0u << 15) | 0x4000u), "pixel vertex limits: -1024 to 1023 pixels (15 bits in 1/16 pixel)");
  CHECK(FT8XX_CMD(FT8XX_CMD_LOADIMAGE) == 0xFFFFFF24u && FT8XX_CMD(FT8XX_CMD_MEMCRC) == 0xFFFFFF18u && FT8XX_CMD(FT8XX_CMD_TEXT) == 0xFFFFFF0Cu && FT8XX_CMD(FT8XX_CMD_MEDIAFIFO) == 0xFFFFFF39u && FT8XX_CMD(FT8XX_CMD_GETPROPS) == 0xFFFFFF25u && FT8XX_CMD(FT8XX_CMD_TRACK) == 0xFFFFFF2Cu && FT8XX_CMD(FT8XX_CMD_SETROTATE) == 0xFFFFFF36u, "co-processor command codes");
  CHECK(sizeof(((FT8XX_TOUCH_CONFIG_Register*)0)->CONFIG) == 4 && sizeof(((FT8XX_SOUND_Register*)0)->SOUND) == 2 && sizeof(FT8XX_SOUND_Register) == 2 && sizeof(FT8XX_TouchTransform) == 24, "REG_TOUCH_CONFIG is a 16-bit register (its image must not be 8 bits), REG_SOUND is 16 bits, the matrix is 6 words");
  CHECK(CmdFT8XX_ACTIVE == 0x00 && CmdFT8XX_STANDBY == 0x41 && CmdFT8XX_SLEEP == 0x42 && CmdFT8XX_PWRDOWN == 0x43 && CmdFT8XX_CLKEXT == 0x44 && CmdFT8XX_CLKINT == 0x48 && CmdFT8XX_PD_ROMS == 0x49 && CmdFT8XX_CLKSEL == 0x61 && CmdFT8XX_RST_PULSE == 0x68 && CmdFT8XX_PINDRIVE == 0x70 && CmdFT8XX_PIN_PD_STATE == 0x71, "host commands");
  CHECK(FT8XX_FCLK_24MHz == 0x02 && FT8XX_FCLK_36MHz == 0x03 && FT8XX_FCLK_48MHz == 0x44 && FT8XX_FCLK_60MHz == 0x45, "CLKSEL parameters: multiplier in [5:0], PLL range in [7:6]");
  CHECK(FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_L1, 13) == 2 && FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_L2, 13) == 4 && FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_L4, 13) == 7 && FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_L8, 13) == 13 && FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_RGB565, 13) == 26 && FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_ARGB1555, 13) == 26 && FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_ARGB4, 13) == 26 && FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_PALETTED8, 13) == 13 && FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_RGB332, 13) == 13 && FT8XX_GetBytesPerPixel(FT8XX_BMP_FORMAT_TEXT8X8, 13) == 0, "line stride of the bitmap formats (sub-byte formats rounded up, special formats refused)");

  //-------------------------------------------------------------------------
  printf("[register access]\n");
  Chip = 3; Setup(); Wr32(0x302014u, 0xA1B2C3D4u); Wr32(0x302070u, 0x000000EEu);
  { uint32_t v = 0; e = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_FREQUENCY, &v); (void)v;
    Wr32(A_REG_FREQUENCY, 0x03938700u); v = 0; e = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_FREQUENCY, &v); CHECK(e == ERR_NONE && v == 0x03938700u && RLog[RCount - 1].addr == A_REG_FREQUENCY && RLog[RCount - 1].n == 4 && BadFrames == 0, "32-bit register: 4 data bytes, little endian value");
    v = 0xFFFFFFFFu; e = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_PCLK, &v); CHECK(e == ERR_NONE && v == 0xEE && RLog[RCount - 1].n == 1, "8-bit register: one data byte");
    Wr32(0x302098u, 0x00008F05u); v = 0xFFFFFFFFu; e = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_GPIOX_DIR, &v); CHECK(e == ERR_NONE && v == 0x8F05 && RLog[RCount - 1].n == 2, "16-bit register: two data bytes");
    e = FT8XX_WriteRegister(&Dev, RegFT8XX_REG_GPIOX, 0x80A5u); CHECK(e == ERR_NONE && WLog[WCount - 1].addr == 0x30209Cu && WLog[WCount - 1].n == 2 && WLog[WCount - 1].val == 0x80A5 && (Mem[0x30209C] == 0xA5) && (Mem[0x30209D] == 0x80), "16-bit write: address with bit 23 set, 2 bytes, low byte first");
    e = FT8XX_WriteRegister(&Dev, RegFT8XX_REG_FREQUENCY, 0x01020304u); CHECK(e == ERR_NONE && WLog[WCount - 1].n == 4 && Rd32(A_REG_FREQUENCY) == 0x01020304u, "32-bit write");
    e = FT8XX_WriteRegister(&Dev, RegFT8XX_REG_PWM_DUTY, 0x1234u); CHECK(e == ERR_NONE && WLog[WCount - 1].n == 1 && Mem[0x3020D4] == 0x34 && Mem[0x3020D5] == 0, "8-bit write sends one byte only");
    v = 7; e = FT8XX_ReadRegister(&Dev, (eFT8XX_Registers)0x30A000u, &v); CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR && v == 7, "address above the special registers refused, no data written");
    CHECK(BadFrames == 0 && BadCS == 0, "no malformed frame, the chip select index is the configured one"); }
  { Setup(); Mem[A_REG_SPI_WIDTH] = 4; Dev.InternalConfig |= FT8XX_USE_EXTRA_DUMMY_BYTE_ON_READ; Wr32(A_REG_FREQUENCY, 0x00112233u);
    uint32_t v = 0; e = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_FREQUENCY, &v); CHECK(e == ERR_NONE && v == 0x00112233u && BadFrames == 0, "two dummy bytes when REG_SPI_WIDTH bit 2 is set"); }
  { Setup(); uint32_t v = 0; SpiFailAt = 1; e = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_FREQUENCY, &v); CHECK(e != ERR_NONE, "SPI error returned by a read");
    SpiFailAt = 1; e = FT8XX_WriteRegister(&Dev, RegFT8XX_REG_GPIOX, 1); CHECK(e != ERR_NONE, "SPI error returned by a write"); }
#ifdef CHECK_NULL_PARAM
  { Setup(); uint32_t v; CHECK(ERR_ERROR_Get(FT8XX_ReadRegister(NULL, RegFT8XX_REG_ID, &v)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_ReadRegister(&Dev, RegFT8XX_REG_ID, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_WriteRegister(NULL, RegFT8XX_REG_ID, 0)) == ERR__PARAMETER_ERROR, "NULL pointers refused (CHECK_NULL_PARAM)"); }
#endif
  { Setup(); e = FT8XX_SendInternalCommand(&Dev, CmdFT8XX_CLKSEL, 0x45); CHECK(e == ERR_NONE && HostCount == 1 && Host[0].b0 == 0x61 && Host[0].b1 == 0x45 && BadFrames == 0, "host command: 01cccccc, parameter, 00");
    e = FT8XX_SendInternalCommand(&Dev, CmdFT8XX_ACTIVE, 0); CHECK(e == ERR_NONE && Host[1].b0 == 0x40 && Host[1].b1 == 0, "ACTIVE is sent as 00 00 00 (logged as 0x40 by the fake)");
    e = FT8XX_SendInternalCommand(&Dev, (eFT8XX_Commands)0x80, 0); CHECK(ERR_ERROR_Get(e) == ERR__UNKNOWN_COMMAND && HostCount == 2, "command above 0x7F refused");
    e = FT8XX_SetDeviceMode(&Dev, FT8XX_POWER_STANDBY); CHECK(e == ERR_NONE && Host[HostCount - 1].b0 == 0x41, "standby");
    e = FT8XX_SetDeviceMode(&Dev, FT8XX_POWER_SLEEP); CHECK(e == ERR_NONE && Host[HostCount - 1].b0 == 0x42, "sleep");
    e = FT8XX_SetDeviceMode(&Dev, FT8XX_POWER_DOWN); CHECK(e == ERR_NONE && Host[HostCount - 1].b0 == 0x43, "power down");
    e = FT8XX_SetDeviceMode(&Dev, FT8XX_POWER_ACTIVE); CHECK(e == ERR_NONE && Host[HostCount - 1].b0 == 0x40, "active"); }

  //-------------------------------------------------------------------------
  printf("[initialization]\n");
  for (int chip = 0; chip < 4; chip++)
  {
    Chip = chip; Setup(); FT8XX_Config c = Conf(); BootReads = 3; CpuResetReads = 2; c.ROMsPowerState = (setFT8XX_ROMpower)(FT8XX_POWER_DOWN_ROM_J1BOOT | FT8XX_POWER_DOWN_ROM_MAIN); // Enumerators of eFT8XX_ROMpower (not shifted)
    e = Init_FT8XX(&Dev, &c); eFT8XX_Devices d = (eFT8XX_Devices)9; (void)FT8XX_GetDeviceID(&Dev, &d);
    CHECK(e == ERR_NONE && (int)d == chip && BadFrames == 0 && BadCS == 0, "chip %d (FT81%d) detected from the chip ID", chip, chip);
    if (chip == 3)
    {
      CHECK(HostCount >= 4 && Host[0].b0 == 0x44 && Host[1].b0 == 0x61 && Host[1].b1 == 0x45 && Host[2].b0 == 0x40 && Host[2].b1 == 0x00, "host commands: external clock, CLKSEL 60 MHz (0x45), ACTIVE, in this order");
      { int pd = -1; for (int i = 0; i < HostCount; i++) if ((Host[i].b0 & 0x3F) == 0x09) pd = i; CHECK(pd == 3 && Host[pd].b0 == 0x49 && Host[pd].b1 == (uint8_t)(0x08 | 0x80), "the ROMs power down uses PD_ROMS (0x49) with the ROM bits in [7:3] (J1BOOT bit 3, MAIN bit 7) and not the PWRDOWN command that stops the core"); }
      { int pw = 0; for (int i = 0; i < HostCount; i++) if (Host[i].b0 == 0x43 || Host[i].b0 == 0x50 || Host[i].b0 == 0x42 || Host[i].b0 == 0x41) ++pw; CHECK(pw == 0, "no power mode command sent during the initialization"); }
      CHECK(Rd32(A_REG_FREQUENCY) == 60000000u, "external 12 MHz clock x 5: REG_FREQUENCY = 60 MHz");
      CHECK(RegVal(0x302034u) == 800 && RegVal(0x30202Cu) == 928 && RegVal(0x302030u) == 88 && RegVal(0x302038u) == 0 && RegVal(0x30203Cu) == 48 && RegVal(0x302048u) == 480 && RegVal(0x302040u) == 525 && RegVal(0x302044u) == 32 && RegVal(0x30204Cu) == 0 && RegVal(0x302050u) == 3, "HSIZE, HCYCLE, HOFFSET, HSYNC0/1, VSIZE, VCYCLE, VOFFSET, VSYNC0/1");
      CHECK((Mem[0x302070] == 2) && FindW(0x302070u, 0) >= 0 && WLog[FindW(0x302070u, 0)].val == 0 && LastW(0x302070u) > FindW(0x302070u, 0) && FindW(0x302070u, 0) < FindW(0x30202Cu, 0) && LastW(0x302070u) > LastW(0x302050u), "PCLK: stopped (0) before the display registers, divider written last");
      CHECK(Mem[0x302068] == 1 && Mem[0x30206C] == 1 && RegVal(0x302058u) == 0, "CSPREAD, PCLK_POL = falling edge, ROTATE = landscape");
      CHECK(Rd32(0x3020D0u) == 1000 && Mem[0x3020D4] == 64, "backlight PWM: 1000 Hz, duty 64");
      CHECK((Rd32(0x302098u) & 0x8000u) != 0 && (Rd32(0x30209Cu) & 0x8000u) != 0, "DISP pin: output (REG_GPIOX_DIR bit 15) and high (REG_GPIOX bit 15)");
      CHECK(Mem[0x3020AC] == 1 && Mem[0x3020B0] == (FT8XX_INT_SWAP_EVENT | FT8XX_INT_TOUCH_EVENT), "interrupts: global enable and mask");
      CHECK(Mem[0x302088] == 0 && Mem[0x302080] == 0 && Mem[0x302084] == 0 && Mem[0x30208C] == 1, "audio: volumes at 0, silence selected and played");
      CHECK(DlCount == 3 && DlLog[0] == 0x02000000u && DlLog[1] == 0x26000007u && DlLog[2] == 0x00000000u && FindCop(0x00, 0) >= 0 && FindCop(0x01, 0) > FindCop(0x00, 0), "first display list: DLSTART, CLEAR_COLOR_RGB(0,0,0), CLEAR(1,1,1), DISPLAY, SWAP (%d words: %08X %08X %08X %08X)", DlCount, (unsigned)DlLog[0], (unsigned)DlLog[1], (unsigned)DlLog[2], (unsigned)DlLog[3]);
      Flush(); CHECK(Dev.Cache.UpdateCount == 0 && Dev.Cache.WriteBufferPointer == Dev.Cache.ReadBufferPointer && Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE), "command FIFO executed and no update pending after the initialization");
      CHECK(PdCount >= 3 && PdLog[0].st == GPIO_STATE_RESET && PdLog[1].st == GPIO_STATE_OUTPUT && PdLog[2].st == GPIO_STATE_SET && (PdLog[2].t - PdLog[1].t) >= 5000u, "PD pin: low, output, high after at least 5 ms (reset pulse)");
    }
  }
  { Chip = 1; Setup(); FT8XX_Config c = Conf(); c.RAM_G_FIFOsize = 16001; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && Dev.RAM_G_FIFO.RAMG_FIFOsize == 16004 && FifoSize == 16004 && FifoBase == 0x100000u - 16004u, "RAM_G FIFO: size aligned on 4 bytes (16001 -> 16004), placed at the end of the RAM_G (CMD_MEDIAFIFO)"); }
  { Chip = 1; Setup(); FT8XX_Config c = Conf(); c.RAM_G_FIFOsize = 0x100000u; e = Init_FT8XX(&Dev, &c); CHECK(e == ERR_NONE && FifoSize == 0x100000u && FifoBase == 0, "RAM_G FIFO of the whole 1 MB RAM_G (the size is not cut by the alignment mask)");
    c.RAM_G_FIFOsize = 0x100001u; Setup(); e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_RANGE, "RAM_G FIFO larger than the RAM_G refused by the initialization"); }
  { Chip = 0; Setup(); FT8XX_Config c = Conf(); c.OscSource = FT8XX_INTERNAL_OSC; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && Mem[A_REG_TRIM] == 14 && HostCount >= 1 && Host[0].b0 == 0x48, "internal oscillator: CLKINT, REG_TRIM closest to 60 MHz (59.9 MHz with 55 MHz + 0.35 MHz per step: 14, not 15 = 60.25 MHz) (%u)", (unsigned)Mem[A_REG_TRIM]);
    CHECK(Rd32(A_REG_FREQUENCY) >= 59900000u - 128u && Rd32(A_REG_FREQUENCY) <= 59900000u + 128u, "REG_FREQUENCY = the frequency measured with the trim kept (REG_CLOCK over 15625 us, x64): %u", (unsigned)Rd32(A_REG_FREQUENCY));
    int maxTrim = 0; for (int i = 0; i < WCount; i++) if (WLog[i].addr == A_REG_TRIM && (int)WLog[i].val > maxTrim) maxTrim = (int)WLog[i].val; CHECK(maxTrim == 15, "the search stops at the first value that reaches the target (%d)", maxTrim); }
  { Chip = 0; Setup(); SpiByteUs = 100; FT8XX_Config c = Conf(); c.OscSource = FT8XX_INTERNAL_OSC; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && Mem[A_REG_TRIM] == 14 && Rd32(A_REG_FREQUENCY) >= 59900000u - 128u && Rd32(A_REG_FREQUENCY) <= 59900000u + 128u, "slow bus (100 us per byte): the time of the transactions is removed from the measure (trim %u, %u Hz)", (unsigned)Mem[A_REG_TRIM], (unsigned)Rd32(A_REG_FREQUENCY)); }
  { Chip = 0; Setup(); TrimBaseHz = 31000000u; TrimStepHz = 1300000u; TrimZeroHz = 59950000u; FT8XX_Config c = Conf(); c.OscSource = FT8XX_INTERNAL_OSC; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && Mem[A_REG_TRIM] == 0 && Rd32(A_REG_FREQUENCY) >= 59950000u - 128u && Rd32(A_REG_FREQUENCY) <= 59950000u + 128u, "factory value (REG_TRIM = 0) closer than the other values: written back (trim %u, %u Hz)", (unsigned)Mem[A_REG_TRIM], (unsigned)Rd32(A_REG_FREQUENCY)); }
  { Chip = 0; Setup(); TrimBaseHz = 31000000u; TrimStepHz = 1300000u; TrimZeroHz = 65000000u; FT8XX_Config c = Conf(); c.OscSource = FT8XX_INTERNAL_OSC; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && Mem[A_REG_TRIM] == 22 && Rd32(A_REG_FREQUENCY) >= 59600000u - 128u && Rd32(A_REG_FREQUENCY) <= 59600000u + 128u, "factory value above the target: the search continues with the values 1 to 31 (22 = 59.6 MHz) (trim %u, %u Hz)", (unsigned)Mem[A_REG_TRIM], (unsigned)Rd32(A_REG_FREQUENCY)); }
  { Chip = 0; Setup(); TrimBaseHz = 40000000u; FT8XX_Config c = Conf(); c.OscSource = FT8XX_INTERNAL_OSC; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && Mem[A_REG_TRIM] == 31 && Rd32(A_REG_FREQUENCY) >= 50850000u - 128u && Rd32(A_REG_FREQUENCY) <= 50850000u + 128u, "internal oscillator that never reaches the target: the maximum (31) is the closest, its frequency is written (%u Hz)", (unsigned)Rd32(A_REG_FREQUENCY));
    int writes32 = 0; for (int i = 0; i < WCount; i++) if (WLog[i].addr == A_REG_TRIM && WLog[i].val > 31) ++writes32; CHECK(writes32 == 0, "no REG_TRIM value above 31 written (REG_TRIM has 5 bits: 32 would restart at 0)"); }
  { Chip = 0; Setup(); TrimBaseHz = 50000000u; TrimStepHz = 0; FT8XX_Config c = Conf(); c.OscSource = FT8XX_INTERNAL_OSC; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && Mem[A_REG_TRIM] == 0 && Rd32(A_REG_FREQUENCY) == ((uint32_t)((uint64_t)15625u * 50000000u / 1000000u) << 6), "REG_TRIM without effect: all the values are tried, the first one is kept (trim %u)", (unsigned)Mem[A_REG_TRIM]); }
  { Chip = 0; Setup(); Dev.fnDelayus = NULL; FT8XX_Config c = Conf(); c.OscSource = FT8XX_INTERNAL_OSC; e = Init_FT8XX(&Dev, &c); CHECK(e != ERR_NONE, "internal oscillator without delay function refused"); }
  { Chip = 2; Setup(); FT8XX_Config c = Conf(); BootReads = 100000; e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT, "REG_ID that never answers: timeout"); }
  { Chip = 2; Setup(); FT8XX_Config c = Conf(); CpuResetReads = 100000; e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT, "engines that never leave the reset: timeout"); }
  { Chip = 2; Setup(); FT8XX_Config c = Conf(); Mem[A_CHIPID + 2] = 0x55; e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__UNKNOWN_DEVICE, "wrong chip ID: unknown device"); }
  { Chip = 2; Setup(); FT8XX_Config c = Conf(); Mem[A_CHIPID + 1] = 0x14; e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__UNKNOWN_DEVICE, "chip ID 0x14 (not an FT81x): unknown device"); }
  { Chip = 2; Setup(); Dev.InterfaceClockSpeed = 31000000u; FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__SPI_FREQUENCY_ERROR && SpiCalls == 0, "SPI above 30 MHz refused before any access");
    Setup(); Dev.InterfaceClockSpeed = 26000000u; c.SPIbitWidth = FT8XX_4bitSPI_QUADSPI; e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__SPI_FREQUENCY_ERROR, "quad SPI above 25 MHz refused"); }
  { Chip = 2; Setup(); FT8XX_Config c = Conf(); c.DummyByteReadCount = FT8XX_TWO_DUMMY_BYTE_ON_READ; e = Init_FT8XX(&Dev, &c); CHECK(e == ERR_NONE && (Mem[A_REG_SPI_WIDTH] & 4) != 0 && BadFrames == 0, "two dummy bytes configured: REG_SPI_WIDTH bit 2 set and the reads that follow use them"); }
  { Chip = 2; Setup(); FT8XX_Config c = Conf(); SpiFailAt = 2; e = Init_FT8XX(&Dev, &c); CHECK(e != ERR_NONE, "SPI error during the initialization returned"); }
  { Chip = 2; Setup(); FT8XX_Config c = Conf(); c.PinDriveStrength = FT8XX_SET_PIN_15mA(FT8XX_PIN_GPIO0) | FT8XX_SET_PIN_20mA(FT8XX_PIN_SPI) | FT8XX_SET_PIN_10mA(FT8XX_PIN_PCLK); c.PinPowerDownState = FT8XX_PD_PIN_DISP_PULL_UP;
    e = Init_FT8XX(&Dev, &c); int s0 = 0, s13 = 0, sB = 0, pd = 0, n70 = 0;
    for (int i = 0; i < HostCount; i++) { if (Host[i].b0 == 0x70) { ++n70; if (Host[i].b1 == ((0x00 << 2) | 2)) ++s0; if (Host[i].b1 == ((0x13 << 2) | 3)) ++s13; if (Host[i].b1 == ((0x0B << 2) | 1)) ++sB; } if (Host[i].b0 == 0x71 && Host[i].b1 == ((0x08 << 2) | 2)) ++pd; }
    CHECK(e == ERR_NONE && n70 == 3 && s0 == 1 && s13 == 1 && sB == 1 && pd == 1, "PINDRIVE sent only for the selected pins: [1:0] strength, [7:2] pin group (GPIO0 = 0, PCLK = 0x0B, SPI = 0x13) ; PIN_PD_STATE for DISP (0x08) = pull-up"); }
#ifdef CHECK_NULL_PARAM
  { Setup(); FT8XX_Config c = Conf(); CHECK(ERR_ERROR_Get(Init_FT8XX(NULL, &c)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(Init_FT8XX(&Dev, NULL)) == ERR__PARAMETER_ERROR, "NULL pointers refused by Init_FT8XX");
    Dev.fnGetCurrentms = NULL; CHECK(ERR_ERROR_Get(Init_FT8XX(&Dev, &c)) == ERR__PARAMETER_ERROR, "no time function refused"); }
  { Chip = 3; Setup(); FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); uint16_t u16 = 0; setFT8XX_InterruptEvents ev = (setFT8XX_InterruptEvents)0; FT8XX_TouchTransform tm; FT8XX_DisplayConfig dc = c.DisplayConfig; uint16_t w = 0;
    CHECK(ERR_ERROR_Get(FT8XX_RAMG_FIFOsizeConfiguration(NULL, 4)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_SetDeviceMode(NULL, FT8XX_POWER_ACTIVE)) == ERR__PARAMETER_ERROR
       && ERR_ERROR_Get(FT8XX_ScreenRotate(NULL, FT8XX_ROTATE_LANDSCAPE)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_SetROMFONTbitmapHandle(NULL, 20, 1)) == ERR__PARAMETER_ERROR
       && ERR_ERROR_Get(FT8XX_GetImageProperties(NULL, NULL, &w, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_DisplayBitmap(NULL, 0, 0, 0, 8, 8, 16, 1, 0, FT8XX_BMP_FORMAT_RGB565)) == ERR__PARAMETER_ERROR,
       "NULL device refused by the functions that use it before any other call");
    CHECK(ERR_ERROR_Get(FT8XX_GetGPIOPinsInputLevel(&Dev, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_GetGPIOPinsInputLevel(NULL, &u16)) == ERR__PARAMETER_ERROR
       && ERR_ERROR_Get(FT8XX_GetInterruptEvents(&Dev, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_GetInterruptEvents(NULL, &ev)) == ERR__PARAMETER_ERROR, "NULL result pointers refused (GPIO levels, interrupt events)");
    CHECK(ERR_ERROR_Get(FT8XX_TOUCH_GetMatrixTransform(&Dev, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_TOUCH_SetMatrixTransform(&Dev, NULL)) == ERR__PARAMETER_ERROR
       && ERR_ERROR_Get(FT8XX_TOUCH_GetMatrixTransform(NULL, &tm)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_TOUCH_Calibrate(&Dev, NULL, &tm)) == ERR__PARAMETER_ERROR
       && ERR_ERROR_Get(FT8XX_TOUCH_Calibrate(&Dev, &dc, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_TOUCH_Calibrate(NULL, &dc, &tm)) == ERR__PARAMETER_ERROR, "NULL pointers refused by the touch matrix and the calibration"); }
#endif

  //-------------------------------------------------------------------------
  printf("[command FIFO]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { const uint32_t P0 = Dev.Cache.WriteBufferPointer; const uint32_t cmds[3] = { FT8XX_COLOR_RGB(1, 2, 3), FT8XX_POINT_SIZE(5), FT8XX_END };
    e = FT8XX_CMD_SendCommands(&Dev, cmds, 3);
    CHECK(e == ERR_NONE && CmdWordAt(P0) == 0x04010203u && CmdWordAt(P0 + 8) == 0x21000000u && Rd32(A_REG_CMD_WRITE) == ((P0 + 12) & 4095u) && Dev.Cache.WriteBufferPointer == ((P0 + 12) & 4095u), "3 commands written at REG_CMD_WRITE, then REG_CMD_WRITE advanced by 12");
    CHECK(Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE) && DlCount == 3 && DlLog[0] == 0x04010203u && DlLog[1] == 0x0D000005u && DlLog[2] == 0x21000000u, "the co-processor executed them in order"); }
  { ResetLogs(); int Bad = 0; uint32_t buf[500];
    for (int chunk = 0; chunk < 3; chunk++) { for (int i = 0; i < 500; i++) buf[i] = 0x03000000u | (uint32_t)((chunk * 500 + i) & 0xFF); if (FT8XX_CMD_SendCommands(&Dev, buf, 500) != ERR_NONE) ++Bad; }
    CHECK(Bad == 0 && DlCount == 1500, "3 x 500 commands (6000 bytes): the buffer of 4096 bytes wraps");
    int Wrong = 0; for (int i = 0; i < DlCount; i++) if (DlLog[i] != (0x03000000u | (uint32_t)(i & 0xFF))) ++Wrong; CHECK(Wrong == 0 && Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE), "no command lost or duplicated at the wrap (%d wrong)", Wrong); }
  { ResetLogs(); uint32_t buf[1024]; for (int i = 0; i < 1024; i++) buf[i] = FT8XX_NOP; const uint64_t t0 = NowUs;
    e = FT8XX_CMD_SendCommands(&Dev, buf, 1024); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_RANGE && (NowUs - t0) < 100000u && DlCount == 0, "4096 bytes can never fit (4 bytes always free): refused at once, not after the 2 s timeout");
    e = FT8XX_CMD_SendCommands(&Dev, buf, 1023); CHECK(e == ERR_NONE && DlCount == 1023, "4092 bytes fit in the empty buffer"); }
  { ResetLogs(); uint32_t buf[1000]; for (int i = 0; i < 1000; i++) buf[i] = FT8XX_NOP; CopStall = true; const uint32_t rp0 = Rd32(A_REG_CMD_READ);
    e = FT8XX_CMD_SendCommands(&Dev, buf, 1000); CHECK(e == ERR_NONE && Rd32(A_REG_CMD_READ) == rp0 && DlCount == 0, "co-processor stopped: 4000 bytes queued");
    e = FT8XX_CMD_CheckTheSpaceAvailable(&Dev, 100, false); CHECK(ERR_ERROR_Get(e) == ERR__NOT_ENOUGH_SPACE, "92 bytes free: 100 bytes requested without wait -> not enough space");
    e = FT8XX_CMD_CheckTheSpaceAvailable(&Dev, 92, false); CHECK(e == ERR_NONE, "92 bytes free: 92 bytes requested -> available");
    uint64_t t0 = NowUs; e = FT8XX_CMD_SendCommands(&Dev, buf, 30); CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT && (NowUs - t0) >= 2000000u && (NowUs - t0) < 2600000u, "120 bytes requested with 92 free and a stopped co-processor: timeout of about 2 s");
    t0 = NowUs; e = FT8XX_CMD_WaitEndGPUprocess(&Dev); CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT && (NowUs - t0) >= 2000000u, "wait of the end of the processing: timeout");
    YieldCalls = 0; Dev.fnYield = FakeYield; t0 = NowUs; e = FT8XX_CMD_WaitEndGPUprocess(&Dev); CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT && YieldCalls > 10, "the yield function is called while waiting (%d calls)", YieldCalls); Dev.fnYield = NULL;
    CopStall = false; e = FT8XX_CMD_WaitEndGPUprocess(&Dev); CHECK(e == ERR_NONE && DlCount == 1000 && Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE), "co-processor released: everything executed"); }
  { ResetLogs(); uint32_t buf[600]; for (int i = 0; i < 600; i++) buf[i] = FT8XX_NOP; CopStall = true; StallReads = 3;
    e = FT8XX_CMD_SendCommands(&Dev, buf, 600); CHECK(e == ERR_NONE, "2400 bytes queued while the co-processor is busy");
    e = FT8XX_CMD_SendCommands(&Dev, buf, 600); CHECK(e == ERR_NONE && DlCount == 1200 && Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE), "2400 more bytes: the driver waits for the co-processor to free the space (the free space is 1692 bytes)"); }
  { ResetLogs(); Flush(); const uint32_t keep = FT8XX_NOP; (void)keep; CopFail = true; uint32_t one = FT8XX_NOP;
    e = FT8XX_CMD_SendCommands(&Dev, &one, 1); e = FT8XX_CMD_WaitEndGPUprocess(&Dev);
    CHECK(ERR_ERROR_Get(e) == ERR__COPROCESSOR_ERROR && Rd32(A_REG_CMD_READ) == 0 && Rd32(A_REG_CMD_WRITE) == 0 && Dev.Cache.WriteBufferPointer == 0 && Dev.Cache.ReadBufferPointer == 0, "REG_CMD_READ = 0xFFF: co-processor error returned and the pointers restarted at 0");
    { int rst = -1, run = -1; for (int i = 0; i < WCount; i++) if (WLog[i].addr == A_REG_CPURESET) { if (WLog[i].val == 1 && rst < 0) rst = i; if (WLog[i].val == 0 && rst >= 0 && run < 0) run = i; } CHECK(rst >= 0 && run > rst, "the graphics engine was put in reset (REG_CPURESET = 1) then restarted (0)"); }
    e = FT8XX_CMD_SendCommands(&Dev, &one, 1); CHECK(e == ERR_NONE && Dev.Cache.WriteBufferPointer == 4, "commands can be sent again"); }
  { Flush(); ResetLogs(); const uint32_t P0 = Dev.Cache.WriteBufferPointer; const uint32_t a[2] = { FT8XX_TAG(1), FT8XX_TAG(2) }, b[1] = { FT8XX_TAG(3) };
    e = FT8XX_CMD_StartUpdate(&Dev); CHECK(e == ERR_NONE && Dev.Cache.UpdateCount == 1, "start of an update");
    e = FT8XX_CMD_SendCommands(&Dev, a, 2); e = FT8XX_CMD_SendCommands(&Dev, b, 1);
    CHECK(Rd32(A_REG_CMD_WRITE) == P0 && DlCount == 0 && CmdWordAt(P0) == 0x03000001u && CmdWordAt(P0 + 8) == 0x03000003u, "inside an update the commands are in the buffer but REG_CMD_WRITE is not written");
    e = FT8XX_CMD_EndUpdate(&Dev); CHECK(e == ERR_NONE && Rd32(A_REG_CMD_WRITE) == ((P0 + 12) & 4095u) && DlCount == 3 && DlLog[0] == 0x03000001u && DlLog[2] == 0x03000003u && BadFrames == 0, "end of the update: the chip select is released, then REG_CMD_WRITE is written (all the commands in one burst)");
    e = FT8XX_CMD_EndUpdate(&Dev); CHECK(e == ERR_NONE && Dev.Cache.UpdateCount == 0 && Rd32(A_REG_CMD_WRITE) == ((P0 + 12) & 4095u), "EndUpdate without StartUpdate: nothing changes");
    e = FT8XX_CMD_StartUpdate(&Dev); e = FT8XX_CMD_StartUpdate(&Dev); const int calls = SpiCalls; e = FT8XX_CMD_SendCommands(&Dev, b, 1); e = FT8XX_CMD_EndUpdate(&Dev); CHECK(Dev.Cache.UpdateCount == 1 && Rd32(A_REG_CMD_WRITE) == ((P0 + 12) & 4095u) && SpiCalls == calls + 1, "nested updates: the write pointer is written only at the last EndUpdate");
    e = FT8XX_CMD_EndUpdate(&Dev); CHECK(e == ERR_NONE && Rd32(A_REG_CMD_WRITE) == ((P0 + 16) & 4095u) && DlCount == 4, "last EndUpdate"); }
  { Flush(); ResetLogs(); CopStall = true; uint32_t pend[3] = { FT8XX_TAG(9), FT8XX_TAG(8), FT8XX_TAG(7) }; e = FT8XX_CMD_SendCommands(&Dev, pend, 3);       // 3 commands queued and not executed
    const uint32_t Wdev = Rd32(A_REG_CMD_WRITE); const uint32_t junk[2] = { FT8XX_TAG(100), FT8XX_TAG(101) };
    e = FT8XX_CMD_StartUpdate(&Dev); e = FT8XX_CMD_SendCommands(&Dev, junk, 2); e = FT8XX_CMD_AbortUpdate(&Dev);
    CHECK(e == ERR_NONE && Dev.Cache.UpdateCount == 0 && Rd32(A_REG_CMD_WRITE) == Wdev && Dev.Cache.WriteBufferPointer == Wdev, "aborted update: the write pointer is the one of the device (the 3 queued commands are kept), not the read pointer");
    CopStall = false; const uint32_t one = FT8XX_TAG(55); e = FT8XX_CMD_SendCommands(&Dev, &one, 1); Flush();
    CHECK(DlCount == 4 && DlLog[0] == 0x03000009u && DlLog[1] == 0x03000008u && DlLog[2] == 0x03000007u && DlLog[3] == 0x03000037u, "the queued commands are executed, the aborted ones never"); }
  { Flush(); CHECK(FT8XX_CMD_AbortUpdate(&Dev) == ERR_NONE, "abort without update: nothing to do"); }
  { Flush(); CopStall = false; Dev.InternalConfig |= FT8XX_DMA_TRANSFER_IN_PROGRESS | FT8XX_TRANSACTION_NUMBER_SET(5); DmaResult = ERR__SPI_BUSY; DmaChecks = 0;
    uint32_t one = FT8XX_NOP; e = FT8XX_CMD_SendCommands(&Dev, &one, 1); CHECK(ERR_ERROR_Get(e) == ERR__SPI_BUSY && DmaChecks == 1 && DmaTxn == 5 && FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig), "DMA in progress: the status is checked with the transaction number (5), busy is returned and the flag is kept");
    DmaResult = ERR_NONE; e = FT8XX_CMD_SendCommands(&Dev, &one, 1); CHECK(e == ERR_NONE && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig), "DMA finished: the flag is cleared and the commands are sent");
    Dev.InternalConfig |= FT8XX_DMA_TRANSFER_IN_PROGRESS; DmaResult = ERR__SPI_OTHER_BUSY; e = FT8XX_CheckDMA(&Dev); CHECK(ERR_ERROR_Get(e) == ERR__SPI_OTHER_BUSY && FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig), "other busy: the flag is kept");
    DmaResult = ERR__BAD_DATA; e = FT8XX_CheckDMA(&Dev); CHECK(ERR_ERROR_Get(e) == ERR__BAD_DATA && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig), "bus error: returned, and the flag is cleared to not block the driver"); DmaResult = ERR_NONE; }
#ifdef CHECK_NULL_PARAM
  { CHECK(ERR_ERROR_Get(FT8XX_CMD_SendCommands(NULL, NULL, 1)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_CMD_WaitEndGPUprocess(NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_CMD_AbortUpdate(NULL)) == ERR__PARAMETER_ERROR, "NULL pointers refused"); }
#endif

  //-------------------------------------------------------------------------
  printf("[memory commands]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { const uint8_t abc[9] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' }; CHECK(Crc32(abc, 9) == 0xCBF43926u, "reference CRC-32 of the test (123456789 = 0xCBF43926)");
    for (int i = 0; i < 100; i++) { Mem[0x2000 + i] = (uint8_t)(i * 7 + 1); }
    uint32_t crc = 0; e = FT8XX_MemCRC(&Dev, 0x2000, 100, &crc);
    CHECK(e == ERR_NONE && crc == Crc32(&Mem[0x2000], 100) && RLog[RCount - 1].n == 4, "MemCRC returns the CRC-32 of the block (the result word is read with 4 bytes)");
    CHECK(FindCop(0x18, 0) >= 0 && CopLog[FindCop(0x18, 0)].a[0] == 0x2000 && CopLog[FindCop(0x18, 0)].a[1] == 100, "CMD_MEMCRC(ptr, num, result)"); }
  { ResetLogs(); memset(&Mem[0x3000], 0xAA, 64); e = FT8XX_MemZero(&Dev, 0x3010, 16, true); CHECK(e == ERR_NONE && Mem[0x300F] == 0xAA && Mem[0x3010] == 0 && Mem[0x301F] == 0 && Mem[0x3020] == 0xAA, "MemZero(ptr, num)");
    e = FT8XX_MemSet(&Dev, 0x3000, 8, 0x5C, true); CHECK(e == ERR_NONE && Mem[0x3000] == 0x5C && Mem[0x3007] == 0x5C && Mem[0x3008] == 0xAA, "MemSet(ptr, value, num): CMD_MEMSET order is ptr, value, num");
    for (int i = 0; i < 16; i++) { Mem[0x4000 + i] = (uint8_t)(0x10 + i); }
    memset(&Mem[0x5000], 0, 16);
    e = FT8XX_MemCopy(&Dev, 0x4000, 0x5000, 16, true); CHECK(e == ERR_NONE && memcmp(&Mem[0x5000], &Mem[0x4000], 16) == 0 && Mem[0x5000] == 0x10 && Mem[0x4000] == 0x10, "MemCopy(source, destination, size) copies from the source to the destination (CMD_MEMCPY is dest, src, num)"); }

  //-------------------------------------------------------------------------
  printf("[RAM_G FIFO]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); c.RAM_G_FIFOsize = 1024; e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); CHECK(e == ERR_NONE && FifoSize == 1024 && FifoBase == 0x100000u - 1024u, "FIFO of 1024 bytes at the end of the RAM_G"); }
  { uint8_t d[100]; for (int i = 0; i < 100; i++) d[i] = (uint8_t)(i * 7 + 3); e = FT8XX_RAMG_SendData(&Dev, d, 100);
    CHECK(e == ERR_NONE && memcmp(&Mem[FifoBase], d, 100) == 0 && Rd32(A_REG_FIFO_WR) == 100 && Dev.RAM_G_FIFO.RAMG_WriteBufferPointer == 100, "100 bytes written at the start of the FIFO, REG_MEDIAFIFO_WRITE = 100");
    uint8_t t[7] = { 1, 2, 3, 4, 5, 6, 7 }; e = FT8XX_RAMG_SendData(&Dev, t, 7); CHECK(e == ERR_NONE && Rd32(A_REG_FIFO_WR) == 108 && memcmp(&Mem[FifoBase + 100], t, 7) == 0 && Mem[FifoBase + 107] == 0, "7 bytes: the last word is padded with 0 (write pointer + 8)"); }
  { Flush(); FifoDrain = true; Wr32(A_REG_FIFO_WR, 0); Dev.RAM_G_FIFO.RAMG_WriteBufferPointer = 0; Dev.RAM_G_FIFO.RAMG_ReadBufferPointer = 0; int Bad = 0; uint32_t total = 0; uint8_t buf[700];
    for (int k = 0; k < 3; k++) { for (int i = 0; i < 700; i++) buf[i] = (uint8_t)((total + (uint32_t)i) * 7u + 3u); if (FT8XX_RAMG_SendData(&Dev, buf, 700) != ERR_NONE) ++Bad; total += 700; }
    int Wrong = 0; for (uint32_t i = total - 1024; i < total; i++) if (Mem[FifoBase + (i % 1024)] != (uint8_t)(i * 7u + 3u)) ++Wrong;
    CHECK(Bad == 0 && Wrong == 0 && Rd32(A_REG_FIFO_WR) == (total % 1024), "3 x 700 bytes in a FIFO of 1024 bytes: split at the end of the FIFO, wrap, pointer = %u (%d bytes wrong)", (unsigned)Rd32(A_REG_FIFO_WR), Wrong); FifoDrain = false; }
  { uint8_t d[1100]; memset(d, 1, sizeof d); e = FT8XX_RAMG_SendData(&Dev, d, 1024); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_MEMORY, "1024 bytes can never fit in a FIFO of 1024 bytes (4 bytes always free): refused at once");
    e = FT8XX_RAMG_SendData(&Dev, d, 1021); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_MEMORY, "1021 bytes: padded to 1024, refused");
    e = FT8XX_RAMG_SendData(&Dev, d, 1100); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_MEMORY, "1100 bytes refused"); }
  { Flush(); Wr32(A_REG_FIFO_RD, 5000); uint8_t d[4] = { 1, 2, 3, 4 }; e = FT8XX_RAMG_SendData(&Dev, d, 4); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_RANGE, "read pointer of the chip out of the FIFO: out of range");
    Wr32(A_REG_FIFO_RD, 0); Wr32(A_REG_FIFO_WR, 0); Dev.RAM_G_FIFO.RAMG_WriteBufferPointer = 0; Dev.RAM_G_FIFO.RAMG_ReadBufferPointer = 0; uint8_t big[1000]; memset(big, 2, sizeof big);
    e = FT8XX_RAMG_SendData(&Dev, big, 1000); CHECK(e == ERR_NONE, "1000 bytes fit"); const uint64_t t0 = NowUs; e = FT8XX_RAMG_SendData(&Dev, big, 100); CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT && (NowUs - t0) >= 2000000u, "the FIFO is full and nobody reads it: timeout");
    e = FT8XX_CMD_StartUpdate(&Dev); e = FT8XX_RAMG_SendData(&Dev, d, 4); CHECK(ERR_ERROR_Get(e) == ERR__NOT_AVAILABLE, "not available during an update"); e = FT8XX_CMD_EndUpdate(&Dev); }
  { Chip = 3; Setup(); FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); uint8_t d[4] = { 1, 2, 3, 4 }; e = FT8XX_RAMG_SendData(&Dev, d, 4); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_MEMORY, "no FIFO configured: nothing can be sent"); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1022); CHECK(ERR_ERROR_Get(e) == ERR__ADDRESS_ALIGNMENT, "FIFO size not aligned on 4 bytes refused"); e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 0x100004u); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_RANGE, "FIFO larger than the RAM_G refused"); }

  //-------------------------------------------------------------------------
  printf("[drawing]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { e = FT8XX_SetColor(&Dev, 10, 20, 30); e = FT8XX_SetPointSize(&Dev, 0x155); e = FT8XX_SetLineWidth(&Dev, 0x20); e = FT8XX_StartDisplayList(&Dev); e = FT8XX_SwapDisplayList(&Dev); e = FT8XX_EndDisplayList(&Dev); e = FT8XX_SaveContext(&Dev); e = FT8XX_RestoreContext(&Dev); e = FT8XX_TriggerInterrupt(&Dev, 12345); e = FT8XX_AppendToDisplayList(&Dev, 0x100, 0x40); Flush();
    CHECK(DlCount == 6 && DlLog[0] == 0x040A141Eu && DlLog[1] == 0x0D000155u && DlLog[2] == 0x0E000020u && DlLog[3] == 0x00000000u && DlLog[4] == 0x22000000u && DlLog[5] == 0x23000000u, "COLOR_RGB, POINT_SIZE, LINE_WIDTH, DISPLAY (end of the list), SAVE_CONTEXT, RESTORE_CONTEXT");
    CHECK(FindCop(0x00, 0) >= 0 && FindCop(0x01, 0) >= 0 && FindCop(0x02, 0) >= 0 && CopLog[FindCop(0x02, 0)].a[0] == 12345 && FindCop(0x1E, 0) >= 0 && CopLog[FindCop(0x1E, 0)].a[0] == 0x100 && CopLog[FindCop(0x1E, 0)].a[1] == 0x40 && Rd32(A_REG_CMD_READ) != 0xFFFu, "DLSTART, SWAP, INTERRUPT(delay), APPEND(ptr, num) executed without co-processor error"); }
  { ResetLogs(); e = FT8XX_DrawPoint(&Dev, 700, 450); e = FT8XX_DrawLine(&Dev, 10, 20, 799, 479); e = FT8XX_DrawRect(&Dev, 600, 300, 150, 100); e = FT8XX_DrawCircle(&Dev, 640, 400, 32); Flush();
    CHECK(DlCount == 11 && DlLog[0] == 0x1F000002u && DlLog[1] == V2F_PX(700, 450) && DlLog[2] == 0x1F000003u && DlLog[3] == V2F_PX(10, 20) && DlLog[4] == V2F_PX(799, 479), "point and line: the coordinates above 511 pixels (800x480 display) need VERTEX2F, VERTEX2II keeps only 9 bits");
    CHECK(DlLog[5] == 0x1F000009u && DlLog[6] == V2F_PX(600, 300) && DlLog[7] == V2F_PX(750, 400), "rectangle: top left and bottom right corners (x + width, y + height)");
    CHECK(DlLog[8] == 0x0D000020u && DlLog[9] == 0x1F000002u && DlLog[10] == V2F_PX(640, 400), "circle: POINT_SIZE, BEGIN(POINTS), vertex"); }
  { ResetLogs(); e = FT8XX_DrawLineStrip(&Dev, 3, FT8XX_POINT(10, 20), FT8XX_POINT(700, 30), FT8XX_POINT(5, 460)); Flush();
    CHECK(e == ERR_NONE && DlCount == 5 && DlLog[0] == 0x1F000004u && DlLog[1] == V2F_PX(10, 20) && DlLog[2] == V2F_PX(700, 30) && DlLog[3] == V2F_PX(5, 460) && DlLog[4] == 0x21000000u, "line strip: BEGIN(LINE_STRIP), the points, END");
    ResetLogs(); e = FT8XX_DrawLineStrip(&Dev, 0); CHECK(e == ERR_NONE && SpiCalls == 0, "no point: nothing sent"); }
  { ResetLogs(); e = FT8XX_DrawCharacter(&Dev, 100, 200, 27, 'A'); Flush(); CHECK(e == ERR_NONE && DlCount == 2 && DlLog[0] == 0x1F000001u && DlLog[1] == V2II(100, 200, 27, 'A'), "character in the visible area of VERTEX2II: BEGIN(BITMAPS), VERTEX2II(x, y, font, character)"); }
  { ResetLogs(); e = FT8XX_DrawCharacter(&Dev, 700, 450, 27, 'A'); Flush(); CHECK(e == ERR_NONE && DlCount == 4 && DlLog[0] == 0x1F000001u && DlLog[1] == 0x05000000u + 27u && DlLog[2] == 0x06000000u + 'A' && DlLog[3] == V2F_PX(700, 450), "character beyond the pixel 511: BITMAP_HANDLE, CELL and VERTEX2F");
    ResetLogs(); e = FT8XX_DrawCharacter(&Dev, 10, 20, 34, 'B'); Flush(); const int rf = FindCop(0x3F, 0); CHECK(e == ERR_NONE && rf >= 0 && CopLog[rf].a[0] == 15 && CopLog[rf].a[1] == 34 && DlCount == 2 && DlLog[1] == V2II(10, 20, 15, 'B'), "font 34 (above the handle 31): ROM font loaded in the handle 15 (CMD_ROMFONT(handle, font)) then used"); }
  { ResetLogs(); e = FT8XX_SetROMFONTbitmapHandle(&Dev, 15, 3); CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR && SpiCalls == 0, "ROM font below 16 refused");
    e = FT8XX_SetROMFONTbitmapHandle(&Dev, 35, 3); CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR, "ROM font above 34 refused"); e = FT8XX_SetROMFONTbitmapHandle(&Dev, 20, 32); CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR, "handle above 31 refused");
    e = FT8XX_SetROMFONTbitmapHandle(&Dev, 34, 31); Flush(); CHECK(e == ERR_NONE && FindCop(0x3F, 0) >= 0 && CopLog[FindCop(0x3F, 0)].a[0] == 31 && CopLog[FindCop(0x3F, 0)].a[1] == 34, "ROM font 34 in the handle 31"); }
  { int Bad = 0, BadLen = 0, Stray = 0; char s[40];
    for (int len = 1; len <= 20; len++)
    {
      for (int i = 0; i < len; i++) { s[i] = (char)('a' + (i % 26)); }
      s[len] = 0; ResetLogs();
      e = FT8XX_DrawText(&Dev, 10, 20, 27, FT8XX_TEXT_OPT_CENTER, "%s", s); Flush(); const int t = FindCop(0x0C, 0);
      if (e != ERR_NONE || t < 0 || strcmp(CopLog[t].text, s) != 0 || CopLog[t].a[0] != (10u | (20u << 16)) || CopLog[t].a[1] != (27u | ((uint32_t)FT8XX_OPT_CENTER << 16))) ++Bad;
      if (t >= 0 && CopLog[t].words != (int)(3 + (len + 1 + 3) / 4)) ++BadLen;
      for (int i = 0; i < DlCount; i++) if (DlLog[i] == 0x00000000u) ++Stray;
      if (Rd32(A_REG_CMD_READ) == 0xFFFu) ++Bad;
    }
    CHECK(Bad == 0, "text of 1 to 20 characters: the co-processor gets position, font, options and the same string");
    CHECK(BadLen == 0, "the text is the string and its NUL padded to 4 bytes, nothing more (the length of 3, 7, 11... characters needs no extra word)");
    CHECK(Stray == 0, "no stray 0x00000000 word (DISPLAY command) left in the display list after the text"); }
  { ResetLogs(); char s[330]; memset(s, 'z', 300); s[300] = 0; e = FT8XX_DrawText(&Dev, 0, 0, 20, (setFT8XX_TextOptParam)0, "%s", s); Flush(); const int t = FindCop(0x0C, 0);
    CHECK(ERR_ERROR_Get(e) == ERR__DATA_TRUNCATED && t >= 0 && (int)strlen(CopLog[t].text) == (FT8XX_TEXT_BUFFER_SIZE_ALIGNED - 1) && DlCount == 1, "text longer than the buffer: truncated to %d characters, truncation reported after the text was sent", (int)(FT8XX_TEXT_BUFFER_SIZE_ALIGNED - 1));
    ResetLogs(); e = FT8XX_DrawText(&Dev, 5, 6, 34, (setFT8XX_TextOptParam)0, "%d:%02d", 12, 5); Flush(); const int t2 = FindCop(0x0C, 0); CHECK(e == ERR_NONE && t2 >= 0 && strcmp(CopLog[t2].text, "12:05") == 0 && FindCop(0x3F, 0) >= 0 && (CopLog[t2].a[1] & 0xFFFF) == 15, "printf format and arguments, font 34 loaded in the handle 15");
    ResetLogs(); e = FT8XX_DrawText(&Dev, 0, 0, 27, (setFT8XX_TextOptParam)0, "%s", ""); CHECK(e == ERR_NONE && SpiCalls == 0, "empty text: nothing sent");
#ifdef CHECK_NULL_PARAM
    e = FT8XX_DrawText(&Dev, 0, 0, 27, (setFT8XX_TextOptParam)0, NULL); CHECK(ERR_ERROR_Get(e) == ERR__NULL_POINTER, "NULL format refused");
#endif
  }
  { ResetLogs(); CopStall = true; uint32_t fill[1000]; for (int i = 0; i < 1000; i++) fill[i] = FT8XX_NOP; (void)FT8XX_CMD_SendCommands(&Dev, fill, 1000); const uint32_t Wdev = Rd32(A_REG_CMD_WRITE);
    e = FT8XX_DrawText(&Dev, 0, 0, 27, (setFT8XX_TextOptParam)0, "%s", "this text needs more room than the 92 bytes left in the buffer, which the stopped co-processor never frees up");
    CHECK(e != ERR_NONE && Dev.Cache.UpdateCount == 0 && Rd32(A_REG_CMD_WRITE) == Wdev && Dev.Cache.WriteBufferPointer == Wdev, "text that does not fit: error returned, update aborted, pointers back to the device values"); CopStall = false; Flush(); }
  { ResetLogs(); e = FT8XX_DisplayBitmap(&Dev, 0x1000, 20, 30, 64, 32, 128, 2, 90, FT8XX_BMP_FORMAT_RGB565); Flush();
    CHECK(e == ERR_NONE && DlCount >= 10 && DlLog[0] == 0x05000000u && DlLog[1] == (0x01000000u | (0x1000u)) && DlLog[2] == (0x07000000u | (7u << 19) | (128u << 9) | 32u), "BITMAP_HANDLE(0), BITMAP_SOURCE (RAM_G + offset), BITMAP_LAYOUT (format, stride, height)");
    CHECK(DlLog[3] == (0x28000000u | ((128u >> 10) << 2) | (32u >> 9)) && DlLog[4] == (0x08000000u | (128u << 9) | 64u) && DlLog[5] == (0x29000000u | (0 << 2) | 0) && DlLog[6] == 0x1F000001u, "LAYOUT_H, BITMAP_SIZE (NEAREST, BORDER both ways = 0, scaled size 128x64), SIZE_H, BEGIN(BITMAPS)");
    const int tr = FindCop(0x27, 0), sc = FindCop(0x28, 0), ro = FindCop(0x29, 0);
    CHECK(tr >= 0 && sc > tr && ro > sc && FindCop(0x26, 0) >= 0 && FindCop(0x2A, 0) > ro && CopLog[tr].a[0] == (64u << 16) && CopLog[tr].a[1] == (32u << 16) && CopLog[sc].a[0] == (2u << 16) && CopLog[ro].a[0] == (90u * 65536u / 360u), "matrix: LOADIDENTITY, TRANSLATE(+scaled center), SCALE(2), ROTATE(90 degrees = 16384), TRANSLATE(-center), SETMATRIX");
    const int tr2 = FindCop(0x27, tr + 1); CHECK(tr2 > ro && CopLog[tr2].a[0] == (uint32_t)(-32 * 65536) && CopLog[tr2].a[1] == (uint32_t)(-16 * 65536), "second TRANSLATE: -(width / 2), -(height / 2) in 16.16 (negative values)");
    CHECK(DlLog[DlCount - 1] == V2F_PX(20, 30) && DlLog[DlCount - 2] == 0x06000000u, "the bitmap is drawn at x, y (beyond 511 too: VERTEX2F) with the cell 0");
    ResetLogs(); e = FT8XX_DisplayBitmap(&Dev, 0, 0, 0, 64, 32, 128, 0, 0, FT8XX_BMP_FORMAT_RGB565); CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR && SpiCalls == 0, "scale 0 refused");
    e = FT8XX_DisplayBitmap(&Dev, 0, 0, 0, 500, 32, 128, 2, 0, FT8XX_BMP_FORMAT_RGB565); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_RANGE, "scaled width above 800 refused"); }

  //-------------------------------------------------------------------------
  printf("[images]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); c.RAM_G_FIFOsize = 4096; e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { static uint8_t blob[4200]; uint16_t w = 0, h = 0; int Bad = 0, BadSize = 0;
    for (int L = 0; L <= 9; L++)
    {
      memset(blob, 0, sizeof blob); blob[0] = 20; blob[2] = 10; blob[4] = (uint8_t)L; for (int i = 0; i < L; i++) blob[8 + i] = (uint8_t)(0xA0 + i); const uint32_t size = 8 + (uint32_t)L; w = h = 0; memset(&Mem[0x1000], 0, 16);
      ResetLogs(); e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0x1000, blob, size, &w, &h);
      if (e != ERR_NONE || w != 20 || h != 10 || memcmp(&Mem[0x1000], &blob[8], (size_t)L) != 0 || (LastLoadOptions & 16u) != 0) { ++Bad; }
      if (LastImg.addr != 0x1000) { ++BadSize; }
    }
    CHECK(Bad == 0 && BadSize == 0, "image in the command buffer, sizes 8 to 17 bytes (tail of 0 to 3 bytes): decoded, width and height read back (results of CMD_GETPROPS)");
    static uint8_t shifted[64]; memset(shifted, 0, sizeof shifted); memcpy(&shifted[1], blob, 17); e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0x2000, &shifted[1], 17, &w, &h);
    CHECK(e == ERR_NONE && w == 20 && h == 10 && memcmp(&Mem[0x2000], &blob[8], 9) == 0, "data pointer not aligned on 4 bytes: same result (no word access on the pointer)");
    { uint32_t d = 0; (void)d; e = FT8XX_GetImageProperties(&Dev, &d, &w, &h); CHECK(e == ERR_NONE && d == 0x2000u + 20u * 10u * 2u && w == 20 && h == 10, "GetImageProperties: end address, width and height (the result words are read with 4 bytes)"); }
    e = FT8XX_GetImageProperties(&Dev, NULL, NULL, NULL); CHECK(e == ERR_NONE, "all the outputs can be NULL");
    memset(blob, 0, sizeof blob); blob[0] = 40; blob[2] = 30; blob[4] = 0xB8; blob[5] = 0x0B; for (int i = 0; i < 3000; i++) blob[8 + i] = (uint8_t)(i * 3 + 1); ResetLogs();
    e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0x4000, blob, 8 + 3000, &w, &h); CHECK(e == ERR_NONE && w == 40 && h == 30 && memcmp(&Mem[0x4000], &blob[8], 3000) == 0, "3000 bytes in the command buffer");
    memset(blob, 0, sizeof blob); blob[0] = 50; blob[2] = 60; blob[4] = (uint8_t)(4080 - 8); blob[5] = (uint8_t)((4080 - 8) >> 8); e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0x6000, blob, 4080, &w, &h);
    CHECK(e == ERR_NONE && w == 50 && h == 60, "4080 bytes + the command (12 bytes) = 4092 bytes: exactly the free space of the empty buffer");
    memset(blob, 0, sizeof blob); blob[0] = 5; blob[2] = 6; blob[4] = (uint8_t)(4084 - 8); blob[5] = (uint8_t)((4084 - 8) >> 8); e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0x6000, blob, 4084, &w, &h); CHECK(ERR_ERROR_Get(e) == ERR__NOT_ENOUGH_SPACE, "4084 bytes can never fit in the command buffer");
    memset(blob, 0, sizeof blob); blob[0] = 15; blob[2] = 25; blob[4] = 92; for (int i = 0; i < 92; i++) blob[8 + i] = (uint8_t)(0x40 + i); ResetLogs();
    e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInFIFO, 0x7000, blob, 100, &w, &h); CHECK(e == ERR_NONE && w == 15 && h == 25 && (LastLoadOptions & 16u) != 0 && memcmp(&Mem[0x7000], &blob[8], 92) == 0, "image sent through the RAM_G FIFO: option MEDIAFIFO set, data decoded");
    memset(blob, 0, sizeof blob); blob[0] = 3; blob[2] = 4; blob[4] = 5; blob[8] = 7; e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataAuto, 0x7100, blob, 13, &w, &h); CHECK(e == ERR_NONE && w == 3 && h == 4 && (LastLoadOptions & 16u) == 0 && Mem[0x7100] == 7, "automatic choice: small image in the command buffer");
    CHECK(((LastLoadOptions & 2u) != 0) && ((LastLoadOptions & 1u) == 0), "options: RGB565 (0) and NODL (2) (no display list generated, no monochrome)"); }
  { Flush(); uint16_t w = 0, h = 0; uint32_t fill[600]; for (int i = 0; i < 600; i++) fill[i] = FT8XX_NOP; CopStall = true; StallReads = 0; (void)FT8XX_CMD_SendCommands(&Dev, fill, 600);          // 2400 bytes queued, not executed
    static uint8_t big[2300]; memset(big, 0, sizeof big); big[0] = 11; big[2] = 12; big[4] = (uint8_t)((2300 - 8) & 0xFF); big[5] = (uint8_t)((2300 - 8) >> 8); for (int i = 8; i < 2300; i++) big[i] = (uint8_t)(i * 5);
    StallReads = 4; e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0x9000, big, 2300, &w, &h); CHECK(e == ERR_NONE && w == 11 && h == 12 && memcmp(&Mem[0x9000], &big[8], 2292) == 0, "image that needs more space than the free space of the command buffer: the driver waits for the co-processor before it starts the update"); }
  { Flush(); uint16_t w = 0, h = 0; static uint8_t blob[100]; memset(blob, 0, sizeof blob); blob[0] = 3; blob[2] = 3; blob[4] = 4;
    e = FT8XX_CMD_StartUpdate(&Dev); e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0, blob, 12, &w, &h); CHECK(ERR_ERROR_Get(e) == ERR__NOT_AVAILABLE, "width and height cannot be read during an update");
    e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0x8000, blob, 12, NULL, NULL); CHECK(e == ERR_NONE, "without result, an image can be loaded inside an update"); e = FT8XX_CMD_EndUpdate(&Dev); Flush(); CHECK(LastImg.addr == 0x8000 && LastImg.w == 3, "...and it is decoded at the end of the update"); }

  //-------------------------------------------------------------------------
  printf("[GPIO, interrupts, backlight]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); CHECK(e == ERR_NONE && (Rd32(0x30209Cu) & 0x0200u) == 0, "INT_N open drain by default: REG_GPIOX bit 9 clear"); }
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); c.InterruptPinType = FT8XX_INT_N_PUSH_PULL; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && (Rd32(0x30209Cu) & 0x8200u) == 0x8200u, "INT_N push-pull: REG_GPIOX bit 9 set by the initialization, DISP high (0x%04X)", (unsigned)Rd32(0x30209Cu));
    e = FT8XX_SetGPIOPinsOutputLevel(&Dev, 0x0000, 0xFFFF); CHECK(e == ERR_NONE && Rd32(0x30209Cu) == 0x0200u, "INT_N push-pull kept when all the pins change, whatever the change mask (0x%04X)", (unsigned)Rd32(0x30209Cu)); }
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); Dev.GPIOsOutLevel = 0x0200u; e = Init_FT8XX(&Dev, &c); CHECK(e == ERR_NONE && (Rd32(0x30209Cu) & 0x0200u) == 0, "a new initialization with the open drain output clears the push-pull of the previous one"); }
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { e = FT8XX_SetGPIOPinsDirection(&Dev, 0x05, FT8XX_GPIO_Mask); CHECK(e == ERR_NONE && Rd32(0x302098u) == 0x800Au && WLog[WCount - 1].n == 2, "direction: 1 = input in the driver (GPIO0 and GPIO2 inputs), REG_GPIOX_DIR 1 = output: 0x800A, DISP always an output");
    e = FT8XX_SetGPIOPinsDirection(&Dev, 0x00, 0x01); CHECK(e == ERR_NONE && Rd32(0x302098u) == 0x800Bu, "only the selected pin changes");
    e = FT8XX_SetGPIOPinsOutputLevel(&Dev, 0x8005, FT8XX_GPIO_DISP_Mask); CHECK(e == ERR_NONE && Rd32(0x30209Cu) == 0x8005u, "levels: GPIO0, GPIO2 and DISP high");
    e = FT8XX_SetGPIOPinsOutputLevel(&Dev, 0x0000, FT8XX_DISP_Mask); CHECK(e == ERR_NONE && Rd32(0x30209Cu) == 0x0005u, "only the DISP pin changed");
    e = FT8XX_ConfigurePins(&Dev, 0x0C, 0x8003); CHECK(e == ERR_NONE && Rd32(0x302098u) == 0x8003u && Rd32(0x30209Cu) == 0x8003u, "ConfigurePins: direction of GPIO0-3 (1 = input: GPIO2 and GPIO3), levels of GPIO0-3 and DISP");
    Wr32(0x30209Cu, 0x0000B1A5u); uint16_t pins = 0; e = FT8XX_GetGPIOPinsInputLevel(&Dev, &pins); CHECK(e == ERR_NONE && pins == 0xB1A5u, "input levels read from REG_GPIOX"); }
#ifdef USE_GENERICS_DEFINED
  { PORT_Interface port; memset(&port, 0, sizeof port); port.InterfaceDevice = &Dev; port.UniqueID = FT8XX_UNIQUE_ID; GPIO_Interface pin; memset(&pin, 0, sizeof pin); pin.InterfaceDevice = &Dev; pin.UniqueID = FT8XX_UNIQUE_ID; pin.PinBitMask = FT8XX_GPIO2_Mask;
    e = FT8XX_SetPORTdirection_Gen(&port, 0x00, 0x0F); CHECK(e == ERR_NONE && Rd32(0x302098u) == 0x800Fu, "generic PORT: direction (all outputs)");
    e = FT8XX_SetPORToutputLevel_Gen(&port, 0x0A, 0x0F); CHECK(e == ERR_NONE && (Rd32(0x30209Cu) & 0x0Fu) == 0x0Au, "generic PORT: output level");
    uint32_t lv = 0; Wr32(0x30209Cu, 0x8006u); e = FT8XX_GetPORTinputLevel_Gen(&port, &lv, 0x0F); CHECK(e == ERR_NONE && lv == 0x06u, "generic PORT: input level masked");
    e = FT8XX_SetPinState_Gen(&pin, GPIO_STATE_INPUT); CHECK(e == ERR_NONE && (Rd32(0x302098u) & 0x04u) == 0, "generic GPIO: input");
    e = FT8XX_SetPinState_Gen(&pin, GPIO_STATE_OUTPUT); e = FT8XX_SetPinState_Gen(&pin, GPIO_STATE_SET); CHECK(e == ERR_NONE && (Rd32(0x302098u) & 0x04u) != 0 && (Rd32(0x30209Cu) & 0x04u) != 0, "generic GPIO: output high");
    e = FT8XX_SetPinState_Gen(&pin, GPIO_STATE_TOGGLE); CHECK(e == ERR_NONE && (Rd32(0x30209Cu) & 0x04u) == 0, "generic GPIO: toggle");
    eGPIO_State st = GPIO_STATE_SET; Wr32(0x30209Cu, 0x0004u); e = FT8XX_GetPinInputLevel_Gen(&pin, &st); CHECK(e == ERR_NONE && st == GPIO_STATE_SET, "generic GPIO: input level high");
    pin.UniqueID = 1; CHECK(ERR_ERROR_Get(FT8XX_SetPinState_Gen(&pin, GPIO_STATE_SET)) == ERR__UNKNOWN_ELEMENT, "bad unique ID refused"); }
#endif
  { e = FT8XX_ConfigureInterrupt(&Dev, (setFT8XX_InterruptEvents)(FT8XX_INT_SWAP_EVENT | FT8XX_INT_CMDEMPTY_EVENT)); CHECK(e == ERR_NONE && Mem[0x3020AC] == 1 && Mem[0x3020B0] == 0x21, "interrupts enabled: global enable and mask 0x21");
    e = FT8XX_ConfigureInterrupt(&Dev, FT8XX_INT_DISABLE_INTERRUPT); CHECK(e == ERR_NONE && Mem[0x3020AC] == 0 && Mem[0x3020B0] == 0, "interrupts disabled");
    Mem[0x3020A8] = 0x41; setFT8XX_InterruptEvents ev = 0; e = FT8XX_GetInterruptEvents(&Dev, &ev); CHECK(e == ERR_NONE && ev == 0x41, "events read"); e = FT8XX_GetInterruptEvents(&Dev, &ev); CHECK(e == ERR_NONE && ev == 0, "the flags are cleared by the read"); }
  { e = FT8XX_SetBacklightPWM(&Dev, 249, 10); CHECK(ERR_ERROR_Get(e) == ERR__FREQUENCY_ERROR, "PWM frequency below 250 Hz refused"); e = FT8XX_SetBacklightPWM(&Dev, 10001, 10); CHECK(ERR_ERROR_Get(e) == ERR__FREQUENCY_ERROR, "PWM frequency above 10000 Hz refused");
    e = FT8XX_SetBacklightPWM(&Dev, 500, 129); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_RANGE, "duty cycle above 128 refused"); e = FT8XX_SetBacklightPWM(&Dev, 10000, 128); CHECK(e == ERR_NONE && Rd32(0x3020D0u) == 10000 && Mem[0x3020D4] == 128, "limits accepted");
    ResetLogs(); e = FT8XX_ScreenRotate(&Dev, FT8XX_ROTATE_MIRRORED_INVERTED_PORTRAIT); Flush(); CHECK(e == ERR_NONE && FindCop(0x36, 0) >= 0 && CopLog[FindCop(0x36, 0)].a[0] == 7 && Rd32(0x302058u) == 7, "screen rotation: CMD_SETROTATE(7)"); }

  //-------------------------------------------------------------------------
  printf("[audio]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { e = FT8XX_AUDIO_SetVolume(&Dev, 100, 50); CHECK(e == ERR_NONE && Mem[0x302080] == 100 && Mem[0x302084] == 50, "volumes: playback 100, synthesizer 50");
    e = FT8XX_AUDIO_SetMIDIsound(&Dev, 60, FT8XX_SOUND_SILENCE); CHECK(e == ERR_NONE, "MIDI sound set");
    CHECK(FT8XX_SOUND_DTMF_STAR == 0x2A && FT8XX_SOUND_DTMF_HASH == 0x23 && FT8XX_SOUND_DTMF_0 == 0x30 && FT8XX_SOUND_DTMF_9 == 0x39, "DTMF effects: * is 0x2A (the ASCII code; 0x2C is silent on a FT812, measured), # is 0x23, digits 0x30 to 0x39");
    ResetLogs(); e = FT8XX_AUDIO_SetMIDIsound(&Dev, 69, (eFT8XX_SoundEffect)0x10); CHECK(e == ERR_NONE && WLog[WCount - 1].addr == 0x302088u && WLog[WCount - 1].n == 2 && Rd32(0x302088u) == (0x10u | (69u << 8)), "REG_SOUND is 16 bits: effect in [7:0], MIDI note in [15:8] (programmer guide: (note << 8) | effect), written with 2 bytes (%08X)", (unsigned)Rd32(0x302088u));
    e = FT8XX_AUDIO_PlaySound(&Dev); CHECK(e == ERR_NONE && Mem[0x30208C] == 1, "play"); bool playing = false; e = FT8XX_AUDIO_IsSoundPlaying(&Dev, &playing); CHECK(e == ERR_NONE && playing, "sound playing");
    Mem[0x30208C] = 0; e = FT8XX_AUDIO_IsSoundPlaying(&Dev, &playing); CHECK(e == ERR_NONE && !playing, "sound finished");
    ResetLogs(); e = FT8XX_AUDIO_StopSound(&Dev); CHECK(e == ERR_NONE && Rd32(0x302088u) == 0 && Mem[0x30208C] == 1 && WCount == 2 && WLog[0].addr == 0x302088u, "stop: silence selected, then played"); }
  { ResetLogs(); e = FT8XX_AUDIO_PlayAudio(&Dev, 0x1000, 0x800, 8000, FT8XX_AUDIO_FORMAT_ULAW, true);
    CHECK(e == ERR_NONE && Rd32(0x3020B4u) == 0x1000 && Rd32(0x3020B8u) == 0x800 && Rd32(0x3020C0u) == 8000 && Mem[0x3020C4] == 1 && Mem[0x3020C8] == 1 && Mem[0x3020CC] == 1, "playback: start, length, frequency, format (u-law = 1), loop and play registers");
    e = FT8XX_AUDIO_PlayAudio(&Dev, 0x1004, 0x800, 8000, FT8XX_AUDIO_FORMAT_LINEAR, false); CHECK(ERR_ERROR_Get(e) == ERR__ADDRESS_ALIGNMENT, "start not aligned on 8 bytes refused");
    e = FT8XX_AUDIO_PlayAudio(&Dev, 0x1000, 0x804, 8000, FT8XX_AUDIO_FORMAT_LINEAR, false); CHECK(ERR_ERROR_Get(e) == ERR__ADDRESS_ALIGNMENT, "length not aligned on 8 bytes refused");
    Wr32(0x3020BCu, 0x00012345u); uint32_t rp = 0; e = FT8XX_AUDIO_GetAudioReadPointer(&Dev, &rp); CHECK(e == ERR_NONE && rp == 0x12345u, "read pointer (20 bits)");
    Mem[0x3020CC] = 1; bool pl = false; e = FT8XX_AUDIO_IsAudioPlaying(&Dev, &pl); CHECK(e == ERR_NONE && pl, "audio playing");
    ResetLogs(); e = FT8XX_AUDIO_StopAudio(&Dev); CHECK(e == ERR_NONE && Rd32(0x3020B8u) == 0 && Mem[0x3020CC] == 1, "stop: length 0 then play"); }
  { Mem[0x302088] = 0; ResetLogs(); e = FT8XX_CMD_StartUpdate(&Dev); CHECK(ERR_ERROR_Get(FT8XX_AUDIO_PlaySound(&Dev)) == ERR__NOT_AVAILABLE && ERR_ERROR_Get(FT8XX_AUDIO_SetVolume(&Dev, 1, 1)) == ERR__NOT_AVAILABLE && ERR_ERROR_Get(FT8XX_AUDIO_StopAudio(&Dev)) == ERR__NOT_AVAILABLE, "audio functions refuse an update in progress"); e = FT8XX_CMD_EndUpdate(&Dev); }

  //-------------------------------------------------------------------------
  printf("[touch]\n");
  Chip = 2; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs();
    FT8XX_Config c2 = Conf(); c2.TouchConfig.Resistive.IgnoreShortCircuit = true; c2.TouchConfig.Resistive.SamplerClock = 2; c2.TouchConfig.Mode = FT8XX_RES_TOUCH_FRAME_SYNC; e = FT8XX_TOUCH_Configuration(&Dev, &c2.TouchConfig);
    CHECK(e == ERR_NONE && Mem[0x302104] == 2 && Mem[0x302108] == 1 && Rd32(0x30210Cu) == 6000 && Mem[0x302110] == 3 && Mem[0x302114] == 7 && Rd32(0x302118u) == 1200, "resistive touch (FT812): mode, ADC mode, charge, settle, oversample, threshold");
    CHECK(WLog[LastW(0x302168u)].n == 2 && Rd32(0x302168u) == 0x9382u, "REG_TOUCH_CONFIG written with 16 bits: resistive (bit 15) + ignore short circuit (bit 12) + I2C address 0x38 (bits 10:4) + sampler 2 = 0x9382 (%04X)", (unsigned)Rd32(0x302168u));
    e = FT8XX_TOUCH_Configuration(&Dev, &c.TouchConfig); CHECK(e == ERR_NONE && Rd32(0x302168u) == 0x8381u, "default configuration: REG_TOUCH_CONFIG = 0x8381, the reset value of the datasheet"); }
  { Chip = 3; Setup(); FT8XX_Config c = ConfCap(); c.TouchConfig.Capacitive.UseMultiTouch = true; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && Mem[0x302104] == 3 && Mem[0x302108] == 0 && FT8XX_USE_MULTI_TOUCH(Dev.InternalConfig), "capacitive touch (FT813): REG_CTOUCH_MODE = 3, extended mode (multi-touch) enabled");
    CHECK(WLog[LastW(0x302168u)].n == 2 && (Rd32(0x302168u) & 0x8000u) == 0 && ((Rd32(0x302168u) >> 4) & 0x7Fu) == 0x38 && (Rd32(0x302168u) & 3u) == 1, "REG_TOUCH_CONFIG capacitive: bit 15 = 0, I2C address 0x38, sampler 1 (%04X)", (unsigned)Rd32(0x302168u));
    c.TouchConfig.Capacitive.EnableLowPower = true; c.TouchConfig.Capacitive.Suppress300ms = true; c.TouchConfig.Capacitive.UseMultiTouch = false; e = FT8XX_TOUCH_Configuration(&Dev, &c.TouchConfig);
    CHECK(e == ERR_NONE && (Rd32(0x302168u) & 0x0804u) == 0x0804u && Mem[0x302108] == 1 && !FT8XX_USE_MULTI_TOUCH(Dev.InternalConfig), "low power (bit 11) and suppress 300 ms (bit 2), compatibility mode (REG_CTOUCH_EXTENDED = 1) (%04X)", (unsigned)Rd32(0x302168u)); }
  { Chip = 3; Setup(); FT8XX_Config c = ConfCap(); c.TouchConfig.Capacitive.UseMultiTouch = true; e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); const uint32_t P0 = Dev.Cache.WriteBufferPointer; (void)P0;
    e = FT8XX_TOUCH_SetTracker(&Dev, -5, 200, 50, 40, 7); Flush(); const int t = FindCop(0x2C, 0); CHECK(e == ERR_NONE && t >= 0 && CopLog[t].a[0] == (0xFFFBu | (200u << 16)) && CopLog[t].a[1] == (50u | (40u << 16)) && CopLog[t].a[2] == 7, "CMD_TRACK(x, y, w, h, tag): 16-bit pairs and the tag");
    Wr32(0x309000u, 7u | (0x1234u << 16)); Wr32(0x309008u, 9u | (0xBEEFu << 16)); uint8_t tag = 0; uint16_t val = 0; e = FT8XX_TOUCH_GetTracker(&Dev, 0, &tag, &val); CHECK(e == ERR_NONE && tag == 7 && val == 0x1234 && RLog[RCount - 1].n == 4, "tracker 0: tag in [7:0], value in [31:16]");
    e = FT8XX_TOUCH_GetTracker(&Dev, 2, &tag, &val); CHECK(e == ERR_NONE && tag == 9 && val == 0xBEEF, "tracker 2 (REG_TRACKER_2)"); e = FT8XX_TOUCH_GetTracker(&Dev, 5, &tag, &val); CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR, "tracker 5 refused");
    Wr32(0x302124u, (100u << 16) | 200u); Wr32(0x30212Cu, 0x2A); Wr32(0x302128u, (111u << 16) | 222u); int16_t x = 0, y = 0; uint8_t tg = 0; uint16_t xt = 0, yt = 0; e = FT8XX_TOUCH_GetPoint(&Dev, 0, &x, &y, &tg, &xt, &yt);
    CHECK(e == ERR_NONE && x == 100 && y == 200 && tg == 0x2A && xt == 111 && yt == 222, "touch point 0: X [31:16], Y [15:0], tag and tag position");
    Wr32(0x302124u, 0x80008000u); e = FT8XX_TOUCH_GetPoint(&Dev, 0, &x, &y, NULL, NULL, NULL); CHECK(e == ERR_NONE && x == -32768 && y == -32768, "no touch: -32768, -32768 (signed values)");
    Wr32(0x30211Cu, (300u << 16) | 40u); e = FT8XX_TOUCH_GetPoint(&Dev, 1, &x, &y, NULL, NULL, NULL); CHECK(e == ERR_NONE && x == 300 && y == 40, "touch point 1 (REG_CTOUCH_TOUCH1_XY)");
    Wr32(0x30216Cu, 0x0210u); Wr32(0x302120u, 0x0345u); e = FT8XX_TOUCH_GetPoint(&Dev, 4, &x, &y, NULL, NULL, NULL); CHECK(e == ERR_NONE && x == 0x210 && y == 0x345, "touch point 4: X in REG_CTOUCH_TOUCH4_X, Y in REG_CTOUCH_TOUCH4_Y");
    e = FT8XX_TOUCH_GetPoint(&Dev, 5, &x, &y, NULL, NULL, NULL); CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR, "touch point 5 refused");
    FT8XX_TouchTransform m; for (int i = 0; i < 6; i++) m.TRANSFORM[i] = 0x10000u * (uint32_t)(i + 1) + 5u; ResetLogs(); e = FT8XX_TOUCH_SetMatrixTransform(&Dev, &m); int ok = (e == ERR_NONE); for (int i = 0; i < 6; i++) ok &= (Rd32(0x302150u + 4u * (uint32_t)i) == m.TRANSFORM[i]) && (WLog[i].addr == 0x302150u + 4u * (uint32_t)i);
    CHECK(ok, "the 6 coefficients written to REG_TOUCH_TRANSFORM_A to F"); FT8XX_TouchTransform g; memset(&g, 0, sizeof g); e = FT8XX_TOUCH_GetMatrixTransform(&Dev, &g); CHECK(e == ERR_NONE && memcmp(&g, &m, sizeof g) == 0, "the 6 coefficients read back in the matrix"); }
  // Touch matrix kept per screen: FT8XX_TouchConfig.Transform is written by Init_FT8XX() (resistive screens only)
  { FT8XX_TouchTransform ma, mb, g, before; for (int i = 0; i < 6; i++) { ma.TRANSFORM[i] = 0x10000u * (uint32_t)(i + 1) + 5u; mb.TRANSFORM[i] = 0x20000u * (uint32_t)(i + 7) + 9u; }
    Chip = 2; Setup(); FT8XX_Config c = Conf(); c.TouchConfig.Transform = &ma; e = Init_FT8XX(&Dev, &c); memset(&g, 0, sizeof g);
    CHECK(e == ERR_NONE && FT8XX_TOUCH_GetMatrixTransform(&Dev, &g) == ERR_NONE && memcmp(&g, &ma, sizeof g) == 0, "Init with a touch matrix in the configuration: the 6 coefficients are in the device (resistive FT81X)");
    Chip = 2; Setup(); c = Conf(); c.TouchConfig.Transform = &mb; e = Init_FT8XX(&Dev, &c); memset(&g, 0, sizeof g);
    CHECK(e == ERR_NONE && FT8XX_TOUCH_GetMatrixTransform(&Dev, &g) == ERR_NONE && memcmp(&g, &mb, sizeof g) == 0 && memcmp(&g, &ma, sizeof g) != 0, "another screen with its own matrix: its own coefficients");
    Chip = 2; Setup(); memset(&before, 0, sizeof before); FT8XX_TOUCH_GetMatrixTransform(&Dev, &before); c = Conf(); e = Init_FT8XX(&Dev, &c); memset(&g, 0, sizeof g);
    CHECK(e == ERR_NONE && FT8XX_TOUCH_GetMatrixTransform(&Dev, &g) == ERR_NONE && memcmp(&g, &before, sizeof g) == 0, "no matrix in the configuration (NULL): the matrix of the device is not touched");
    Chip = 3; Setup(); memset(&before, 0, sizeof before); FT8XX_TOUCH_GetMatrixTransform(&Dev, &before); c = ConfCap(); c.TouchConfig.Transform = &ma; e = Init_FT8XX(&Dev, &c); memset(&g, 0, sizeof g);
    CHECK(e == ERR_NONE && FT8XX_TOUCH_GetMatrixTransform(&Dev, &g) == ERR_NONE && memcmp(&g, &before, sizeof g) == 0, "capacitive screen: the matrix is ignored (the coordinates come from the touch controller)");
#ifdef FT8XX_USE_FT80X
    Chip = 4; Setup(); FT8XX_Config c8 = Conf80(); c8.TouchConfig.Transform = &mb; e = Init_FT8XX(&Dev, &c8); memset(&g, 0, sizeof g);
    CHECK(e == ERR_NONE && FT8XX_TOUCH_GetMatrixTransform(&Dev, &g) == ERR_NONE && memcmp(&g, &mb, sizeof g) == 0, "FT800: the matrix of the configuration reaches the registers of the FT800 (other addresses)");
#endif
  }
  { Chip = 3; Setup(); FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); FT8XX_TouchTransform m; FT8XX_DisplayConfig dc = c.DisplayConfig; e = FT8XX_TOUCH_Calibrate(&Dev, &dc, &m); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "manual calibration refused on a capacitive device"); }
  { Chip = 2; Setup(); FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs();                          // Hoffset = 88 and Voffset = 32 (the display timing): the dots are still at 15 %% of the screen
    // the real transform that the user will get: screen = M * touch (touch values of the 10-bit ADC)
    const double a = 0.80, b = 0.02, cc = -5.0, d = 0.01, ee = 0.50, f = 3.0; const double det = a * ee - b * d;
    const double DX[3] = { 800 * 15 / 100, 800 * 85 / 100, 800 / 2 }, DY[3] = { 480 * 15 / 100, 480 / 2, 480 * 85 / 100 };
    for (int i = 0; i < 3; i++) { const double sx = DX[i] - cc, sy = DY[i] - f; const double tx = (sx * ee - b * sy) / det, ty = (a * sy - d * sx) / det; TouchScript[3 * i + 0] = 0x80000000u; TouchScript[3 * i + 1] = 0x80000000u; TouchScript[3 * i + 2] = ((uint32_t)(tx + 0.5) << 16) | (uint32_t)(ty + 0.5); }
    TouchCount = 9; FT8XX_TouchTransform m; memset(&m, 0, sizeof m); e = FT8XX_TOUCH_Calibrate(&Dev, &c.DisplayConfig, &m);
    double A = (int32_t)m.Regs.TRANSFORM_A / 65536.0, B = (int32_t)m.Regs.TRANSFORM_B / 65536.0, C = (int32_t)m.Regs.TRANSFORM_C / 65536.0, D = (int32_t)m.Regs.TRANSFORM_D / 65536.0, E = (int32_t)m.Regs.TRANSFORM_E / 65536.0, F = (int32_t)m.Regs.TRANSFORM_F / 65536.0;
    CHECK(e == ERR_NONE && fabs(A - a) < 0.01 && fabs(B - b) < 0.01 && fabs(C - cc) < 3.0 && fabs(D - d) < 0.01 && fabs(E - ee) < 0.01 && fabs(F - f) < 3.0, "3-point calibration: A=%.4f B=%.4f C=%.2f D=%.4f E=%.4f F=%.2f (expected 0.8 0.02 -5 0.01 0.5 3)", A, B, C, D, E, F);
    int nPoint = 0, nText = 0; for (int i = 0; i < CopCount; i++) if (CopLog[i].cmd == 0x0C) { ++nText; if (strcmp(CopLog[i].text, "Please tap on the dot") == 0) ++nPoint; }
    int xs[3] = { 0, 0, 0 }, np = 0; for (int i = 0; i < DlCount; i++) if (DlLog[i] >> 30 == 1) { if (np < 3) xs[np] = (int)(((DlLog[i] >> 15) & 0x7FFF) / 16); ++np; }
    CHECK(nPoint == 3 && nText == 6 && np == 3 && xs[0] == 120 && xs[1] == 680 && xs[2] == 400, "the 3 calibration dots are displayed at 15 %%, 85 %% and 50 %% of the width, even beyond pixel 511 (x = %d %d %d)", xs[0], xs[1], xs[2]);
    TouchCount = 3; TouchPos = 0; TouchScript[0] = 0x80000000u; TouchScript[1] = 0x80000000u; TouchScript[2] = (500u << 16) | 500u; e = FT8XX_TOUCH_Calibrate(&Dev, &c.DisplayConfig, &m); CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT || ERR_ERROR_Get(e) == ERR__CALIBRATION_ERROR, "a touch that never moves: error (%d)", (int)ERR_ERROR_Get(e)); }

  //-------------------------------------------------------------------------
#if defined(FT8XX_USE_GOODIX_TOUCH) || defined(FT8XX_USE_FOCALTECH_TOUCH) || defined(FT8XX_USE_EXTERNAL_TOUCH)
  printf("[touch controllers with a configuration code (AN336)]\n");
#endif
#ifdef FT8XX_USE_GOODIX_TOUCH
  { Chip = 3; Setup(); AnyCmd = true; RawCount = 0; GoodixCount = 0; FT8XX_Config c = ConfCap(); c.TouchConfig.TouchCtrl = FT8XX_TOUCH_GOODIX;
#ifdef USE_DYNAMIC_INTERFACE
    memset(&GoodixObj, 0, sizeof GoodixObj); GoodixObj.fnGPIO_SetState = FakeGoodixSet; c.TouchConfig.Capacitive.GOODIX = &GoodixObj;
#else
    c.TouchConfig.Capacitive.GOODIX.fnGPIO_SetState = FakeGoodixSet;
#endif
    e = Init_FT8XX(&Dev, &c); AnyCmd = false;
    CHECK(e == ERR_NONE && RawCount >= 304, "Goodix (FT813): the initialization succeeds, the configuration code is sent through the command buffer");
    { uint32_t crc = 0xFFFFFFFFu; for (int i = 0; i < 304 && i < RawCount; i++) { for (int by = 0; by < 4; by++) { crc ^= (uint8_t)(RawWords[RawStart + i] >> (8 * by)); for (int k = 0; k < 8; k++) crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1); } } crc = ~crc;
      CHECK(RawWords[RawStart] == 0xFFFFFF1Au && crc == 0x5310943Du, "the code of 304 words is the one of AN336 section 6.6.3 (CRC-32 of the 1216 bytes = 0x%08X)", (unsigned)crc); }
    int rstOn = -1, cfg = -1, rstOff = -1; for (int i = 0; i < WCount; i++) { if (WLog[i].addr == A_REG_CPURESET && WLog[i].val == 2 && rstOn < 0) rstOn = i; if (WLog[i].addr == 0x302168u && WLog[i].val == 0x05D0u && cfg < 0) cfg = i; if (WLog[i].addr == A_REG_CPURESET && WLog[i].val == 0 && rstOn >= 0 && rstOff < 0) rstOff = i; }
    CHECK(rstOn >= 0 && cfg > rstOn && rstOff > cfg, "touch engine held in reset (REG_CPURESET = 2), REG_TOUCH_CONFIG = 0x05D0, then released (0), in this order");
    CHECK(GoodixCount >= 3 && GoodixLog[0].st == GPIO_STATE_RESET && GoodixLog[1].st == GPIO_STATE_OUTPUT && GoodixLog[GoodixCount - 1].st == GPIO_STATE_INPUT, "GPIO of the Goodix: output low (reset), then input (floating) at the end");
    CHECK(rstOff >= 0 && (GoodixLog[GoodixCount - 1].t - WLog[rstOff].t) >= 55000u && (WLog[rstOff].t - GoodixLog[1].t) >= 100u, "the pin is low more than 100 us before the touch engine restarts, and floats more than 55 ms after the restart");
    e = FT8XX_TOUCH_Configuration(&Dev, &c.TouchConfig); CHECK(e == ERR_NONE, "Goodix: configuration function"); }
  { Chip = 3; Setup(); AnyCmd = true; FT8XX_Config c = ConfCap(); c.TouchConfig.TouchCtrl = FT8XX_TOUCH_GOODIX;
#ifdef USE_DYNAMIC_INTERFACE
    memset(&GoodixObj, 0, sizeof GoodixObj); c.TouchConfig.Capacitive.GOODIX = &GoodixObj;
#endif
    e = Init_FT8XX(&Dev, &c); AnyCmd = false; CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR, "Goodix without the GPIO function of its reset pin: refused"); }
#endif
#ifdef FT8XX_USE_FOCALTECH_TOUCH
  { Chip = 3; Setup(); AnyCmd = true; RawCount = 0; FT8XX_Config c = ConfCap(); c.TouchConfig.TouchCtrl = FT8XX_TOUCH_FOCALTECH_FT6XX6; e = Init_FT8XX(&Dev, &c); AnyCmd = false;
    CHECK(e == ERR_NONE && RawCount >= 304 && RawWords[RawStart] == 0xFFFFFF1Au, "Focaltech FT6xx6: the configuration code is sent");
    CHECK((Rd32(0x302168u) & 0x8u) == 0 && ((Rd32(0x302168u) >> 4) & 0x7Fu) == 0x38 && (Rd32(0x302168u) & 0x8000u) == 0, "REG_TOUCH_CONFIG: vendor bit 3 = 0 for FocalTech (1 = Azoteq), capacitive (%04X)", (unsigned)Rd32(0x302168u)); }
#endif
#ifdef FT8XX_USE_EXTERNAL_TOUCH
  { Chip = 3; Setup(); AnyCmd = true; RawCount = 0; FT8XX_Config c = ConfCap(); c.TouchConfig.TouchCtrl = FT8XX_TOUCH_EXTERNAL_TOUCH; e = Init_FT8XX(&Dev, &c); AnyCmd = false;
    { uint32_t crc = 0xFFFFFFFFu; for (int i = 0; i < 132 && i < RawCount; i++) { for (int by = 0; by < 4; by++) { crc ^= (uint8_t)(RawWords[RawStart + i] >> (8 * by)); for (int k = 0; k < 8; k++) crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1); } } crc = ~crc;
      CHECK(e == ERR_NONE && RawCount >= 132 && crc == 0x74D5A1EFu, "touch host mode (FT811/FT813): the code of 132 words is the one of AN336 section 6.7.2 (CRC-32 = 0x%08X)", (unsigned)crc); }
    ResetLogs(); AckAfterReads = 2; e = FT8XX_ETOUCH_SetPoint(&Dev, 345, 0x8000, 3, 1, true);
    CHECK(e == ERR_NONE && Rd32(0x30210Cu) == 345 && WLog[FindW(0x30210Cu, 0)].n == 2 && Rd32(0x302118u) == 0x8000u && WLog[FindW(0x302118u, 0)].n == 2 && (Rd32(0x302114u) & 0xFu) == (3u | (1u << 3)) && WLog[FindW(0x302114u, 0)].n == 1, "touch host mode: X (16 bits), Y (16 bits) then ID (touch number [2:0], phase bit 3) written in this order");
    CHECK(FindW(0x30210Cu, 0) < FindW(0x302118u, 0) && FindW(0x302118u, 0) < FindW(0x302114u, 0), "the ID register is written last (it tells the engine to read X and Y)");
    uint8_t id = 9, ph = 9; e = FT8XX_ETOUCH_GetACK(&Dev, &id, &ph); CHECK(e == ERR_NONE && id == 3 && ph == 1, "ACK read back: touch ID 3, phase 1");
    AckAfterReads = 100000; uint64_t t0 = NowUs; e = FT8XX_ETOUCH_SetPoint(&Dev, 1, 2, 1, 0, true); CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT && (NowUs - t0) >= FT8XX_ETOUCH_ACK_TIMEOUT_MS * 1000u, "the touch engine never acknowledges: timeout");
    AckAfterReads = 0; e = FT8XX_ETOUCH_SetPoint(&Dev, 10, 20, 0, 0, false); CHECK(e == ERR_NONE, "no wait for the acknowledgement"); }
#endif


  //-------------------------------------------------------------------------
  printf("[fonts]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { e = FT8XX_DrawText(&Dev, 1, 2, 5, (setFT8XX_TextOptParam)0, "A"); Flush(); int t = FindCop(0x0C, 0); CHECK(e == ERR_NONE && t >= 0 && (CopLog[t].a[1] & 0xFFFF) == 5 && FindCop(0x3F, 0) < 0, "font 5 (user bitmap handle): used as it is, no ROM font command");
    ResetLogs(); e = FT8XX_DrawText(&Dev, 1, 2, 20, (setFT8XX_TextOptParam)0, "B"); Flush(); t = FindCop(0x0C, 0); CHECK(e == ERR_NONE && t >= 0 && (CopLog[t].a[1] & 0xFFFF) == 20 && FindCop(0x3F, 0) < 0, "font 20 (ROM font handle 16 to 31): used as it is"); }

  //-------------------------------------------------------------------------
  printf("[FT800 / FT801]\n");
#ifndef FT8XX_USE_FT80X
  { Chip = 4; Setup(); FT8XX_Config c = Conf(); c.Family = (eFT8XX_Family)1; e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED && SpiCalls == 0, "FT80X family refused when the driver is not compiled with FT8XX_USE_FT80X"); }
#else
  for (int bus = 0; bus < FT80X_BUS_COUNT; bus++)                                                    // The same tests over the SPI, then over the I2C host interface
  {
  UseI2C = (bus == 1); if (UseI2C) printf("[FT800 / FT801 over the I2C host interface: the same tests]\n");
  for (int chip = 4; chip <= 5; chip++)
  {
    Chip = chip; Setup(); FT8XX_Config c = Conf80(); BootReads = 2; CpuResetReads = 1; e = Init_FT8XX(&Dev, &c); eFT8XX_Devices d = (eFT8XX_Devices)9; (void)FT8XX_GetDeviceID(&Dev, &d);
    CHECK(e == ERR_NONE && d == (chip == 4 ? FT800 : FT801) && BadFrames == 0 && BadHost == 0 && BadDL == 0, "chip %d: %s detected, only registers and commands of the FT80X used (bad frames %d, host %d, display list %d)", chip, chip == 4 ? "FT800" : "FT801", BadFrames, BadHost, BadDL);
    CHECK(Host[0].b0 == 0x40 && Host[1].b0 == 0x44 && HostCount == 2, "host commands: ACTIVE then CLKEXT, nothing else (no CLKSEL, PD_ROMS, PINDRIVE) (%d commands)", HostCount);
    CHECK(Rd32(A_REG_FREQUENCY) == 48000000u && !Clk36, "external 12 MHz x 4: REG_FREQUENCY = 48 MHz");
    { const int w = FindW(0x302034u, 0); CHECK(w >= 0 && WLog[w].raw == 0x102430u && RegVal(0x302034u) == 480 && WLog[FindW(0x302070u, 0)].raw == 0x10246Cu && WLog[FindW(0x3020D0u, 0)].raw == 0x1024C0u, "registers at the addresses of the FT80X: REG_HSIZE 0x102430, REG_PCLK 0x10246C, REG_PWM_HZ 0x1024C0"); }
    CHECK(RLog[0].raw == 0x102400u || RLog[0].raw == 0x0C0000u, "the first reads are REG_ID (0x102400) or the chip ID (0xC0000)");
    CHECK(Rd32(0x302168u) == 0 && (chip == 4 ? Mem[0x302104] == 3 : Mem[0x302104] == 3), "no REG_TOUCH_CONFIG on the FT80X, touch mode written");
    Flush(); CHECK(Dev.Cache.WriteBufferPointer == Dev.Cache.ReadBufferPointer && Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE) && RLog[RCount - 1].raw == 0x1024E4u, "the command buffer works (REG_CMD_READ is 0x1024E4)");
  }
  { Chip = 4; Setup(); FT8XX_Config c = Conf80(); c.OscSource = FT8XX_INTERNAL_OSC; TrimBaseHz = 45000000u; e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && Mem[A_REG_TRIM] == 9 && HostCount == 1 && Host[0].b0 == 0x40, "internal oscillator: no CLKINT (default), REG_TRIM closest to 48 MHz (48.15 MHz with 45 MHz + 0.35 MHz per step: 9) (%u)", (unsigned)Mem[A_REG_TRIM]);
    CHECK(Rd32(A_REG_FREQUENCY) >= 48150000u - 128u && Rd32(A_REG_FREQUENCY) <= 48150000u + 128u, "REG_FREQUENCY = measured frequency (%u)", (unsigned)Rd32(A_REG_FREQUENCY)); }
  { Chip = 4; Setup(); FT8XX_Config c = Conf80(); c.FclkClockFrequency = FT8XX_FCLK_36MHz; e = Init_FT8XX(&Dev, &c); int h36 = -1; for (int i = 0; i < HostCount; i++) if (Host[i].b0 == 0x61) h36 = i;
    CHECK(e == ERR_NONE && Rd32(A_REG_FREQUENCY) == 36000000u && h36 >= 0 && HostAtW[h36] > (uint32_t)FindW(0x302070u, 0) && Clk36, "36 MHz: CLK36M (0x61) sent after REG_PCLK is not zero, REG_FREQUENCY = 36 MHz"); }
  { Chip = 4; FT8XX_Config c; int bad = 0;
    Setup(); c = Conf80(); c.SPIbitWidth = FT8XX_4bitSPI_QUADSPI; if (ERR_ERROR_Get(Init_FT8XX(&Dev, &c)) != ERR__NOT_SUPPORTED) ++bad;
    Setup(); c = Conf80(); c.PinDriveStrength = FT8XX_SET_PIN_10mA(FT8XX_PIN_GPIO0); if (ERR_ERROR_Get(Init_FT8XX(&Dev, &c)) != ERR__NOT_SUPPORTED) ++bad;
    Setup(); c = Conf80(); c.ROMsPowerState = (setFT8XX_ROMpower)FT8XX_POWER_DOWN_ROM_MAIN; if (ERR_ERROR_Get(Init_FT8XX(&Dev, &c)) != ERR__NOT_SUPPORTED) ++bad;
    Setup(); c = Conf80(); c.RAM_G_FIFOsize = 1024; if (ERR_ERROR_Get(Init_FT8XX(&Dev, &c)) != ERR__NOT_SUPPORTED) ++bad;
    Setup(); c = Conf80(); c.InterruptPinType = FT8XX_INT_N_PUSH_PULL; if (ERR_ERROR_Get(Init_FT8XX(&Dev, &c)) != ERR__NOT_SUPPORTED) ++bad;
    Setup(); c = Conf80(); c.FclkClockFrequency = FT8XX_FCLK_60MHz; if (ERR_ERROR_Get(Init_FT8XX(&Dev, &c)) != ERR__NOT_SUPPORTED) ++bad;
    Setup(); c = Conf80(); c.DisplayConfig.Hsize = 600; if (ERR_ERROR_Get(Init_FT8XX(&Dev, &c)) != ERR__OUT_OF_RANGE) ++bad;
    CHECK(bad == 0 && SpiCalls == 0, "configurations that the FT80X cannot do (quad SPI, pin drive, ROM power down, RAM_G FIFO, push-pull INT_N, 60 MHz, width above 512) refused before any access"); }
  { Chip = 4; Setup(); FT8XX_Config c = Conf80(); (void)Init_FT8XX(&Dev, &c); Chip = 2; Setup(); c = Conf80(); e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT, "FT80X configuration with an FT812 chip: REG_ID is not at the FT80X address, the chip does not answer (timeout)");
    Chip = 4; Setup(); c = Conf(); e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == (UseI2C ? ERR__NOT_SUPPORTED : ERR__DEVICE_TIMEOUT), "FT8XX configuration with an FT800 chip: REG_ID is not at the FT8XX address (timeout); over the I2C the FT810 to FT813 family is refused before (not supported)"); }

  //--- functions on an initialized FT800
  Chip = 4; Setup(); { FT8XX_Config c = Conf80(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { uint32_t buf[500]; int Bad = 0; for (int chunk = 0; chunk < 3; chunk++) { for (int i = 0; i < 500; i++) buf[i] = 0x03000000u | (uint32_t)((chunk * 500 + i) & 0xFF); if (FT8XX_CMD_SendCommands(&Dev, buf, 500) != ERR_NONE) ++Bad; }
    int Wrong = 0; for (int i = 0; i < DlCount; i++) if (DlLog[i] != (0x03000000u | (uint32_t)(i & 0xFF))) ++Wrong; CHECK(Bad == 0 && DlCount == 1500 && Wrong == 0 && BadFrames == 0, "command FIFO of the FT80X (RAM_CMD at 0x108000): 6000 bytes wrap without error");
    { int rawOk = 0; for (int i = 0; i < RCount; i++) if (RLog[i].raw == 0x1024E4u) ++rawOk; CHECK(rawOk > 0, "REG_CMD_READ read at 0x1024E4"); }
    ResetLogs(); const uint8_t abc[9] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' }; memcpy(&Mem[0x2000], abc, 9); uint32_t crc = 0; e = FT8XX_MemCRC(&Dev, 0x2000, 9, &crc); CHECK(e == ERR_NONE && crc == 0xCBF43926u, "MemCRC on the FT80X: the result word is read in RAM_CMD (0x108000 + offset) (%08X)", (unsigned)crc); }
  { e = FT8XX_SetROMFONTbitmapHandle(&Dev, 34, 15); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "no CMD_ROMFONT on the FT80X");
    e = FT8XX_DrawText(&Dev, 0, 0, 34, (setFT8XX_TextOptParam)0, "x"); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "font 34 refused");
    ResetLogs(); e = FT8XX_DrawText(&Dev, 0, 0, 27, (setFT8XX_TextOptParam)0, "ok"); Flush(); CHECK(e == ERR_NONE && FindCop(0x0C, 0) >= 0 && Rd32(A_REG_CMD_READ) != 0xFFFu, "ROM font 27 usable");
    e = FT8XX_RAMG_FIFOsizeConfiguration(&Dev, 1024); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "no media FIFO on the FT80X");
    uint16_t w = 0, h = 0; static uint8_t blob[32]; memset(blob, 0, sizeof blob); blob[0] = 4; blob[2] = 5; e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInFIFO, 0, blob, 8, &w, &h); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "image through the FIFO refused");
    e = FT8XX_LoadImage(&Dev, FT8XX_SourceDataInCmd, 0x3000, blob, 8, &w, &h); CHECK(e == ERR_NONE && w == 4 && h == 5, "image in the command buffer works (CMD_GETPROPS exists)");
    ResetLogs(); e = FT8XX_ScreenRotate(&Dev, FT8XX_ROTATE_PORTRAIT); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED && SpiCalls == 0, "rotation other than 180 degrees refused");
    e = FT8XX_ScreenRotate(&Dev, FT8XX_ROTATE_INVERTED_LANDSCAPE); CHECK(e == ERR_NONE && Mem[0x302058] == 1 && WLog[WCount - 1].raw == 0x102454u, "180 degrees: REG_ROTATE (0x102454) = 1, no CMD_SETROTATE"); }
  { ResetLogs(); e = FT8XX_DisplayBitmap(&Dev, 0x1000, 20, 30, 64, 32, 128, 2, 90, FT8XX_BMP_FORMAT_RGB565); Flush(); CHECK(e == ERR_NONE && DlCount == 8 && BadDL == 0 && Rd32(A_REG_CMD_READ) != 0xFFFu, "bitmap: no BITMAP_LAYOUT_H and no BITMAP_SIZE_H on the FT80X (%d display list words)", DlCount);
    e = FT8XX_DisplayBitmap(&Dev, 0, 0, 0, 300, 32, 600, 2, 0, FT8XX_BMP_FORMAT_RGB565); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_RANGE, "scaled width above 512 refused");
    e = FT8XX_DisplayBitmap(&Dev, 0, 0, 0, 200, 32, 1100, 1, 0, FT8XX_BMP_FORMAT_RGB565); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_RANGE, "stride above 1023 refused (no high bits)"); }
  { e = FT8XX_SetGPIOPinsDirection(&Dev, 0x05, FT8XX_GPIO_Mask); Mem[0x302094] = 0x5C;
    CHECK(e == ERR_NONE && Mem[0x302090] == 0x82 && WLog[WCount - 1].raw == 0x10248Cu && WLog[WCount - 1].n == 1, "GPIO direction: REG_GPIO_DIR (0x10248C) on 8 bits: GPIO1 output = bit 1, DISP output = bit 7 (0x%02X)", Mem[0x302090]);
    e = FT8XX_SetGPIOPinsOutputLevel(&Dev, 0x800F, FT8XX_GPIO_DISP_Mask); CHECK(e == ERR_NONE && Mem[0x302094] == (0x5C | 0x83) && WLog[WCount - 1].raw == 0x102490u, "GPIO level: GPIO0, GPIO1 and DISP (bit 7); the drive strength bits 2 to 6 are kept; GPIO2 and GPIO3 do not exist (0x%02X)", Mem[0x302094]);
    Mem[0x302094] = 0x81; uint16_t pins = 0; e = FT8XX_GetGPIOPinsInputLevel(&Dev, &pins); CHECK(e == ERR_NONE && pins == 0x8001, "inputs: bit 7 of REG_GPIO is DISP (bit 15 of the driver)"); }
  { ResetLogs(); e = FT8XX_SetDeviceMode(&Dev, FT8XX_POWER_DOWN); CHECK(e == ERR_NONE && Host[HostCount - 1].b0 == 0x50, "power down command of the FT80X is 0x50"); BadHost = 0;
    e = FT8XX_AUDIO_SetMIDIsound(&Dev, 69, (eFT8XX_SoundEffect)0x10); CHECK(e == ERR_NONE && WLog[WCount - 1].raw == 0x102484u && WLog[WCount - 1].n == 2 && Rd32(0x302088u) == 0x4510u, "REG_SOUND at 0x102484 on 16 bits");
    e = FT8XX_AUDIO_PlayAudio(&Dev, 0x1000, 0x800, 8000, FT8XX_AUDIO_FORMAT_ULAW, true); CHECK(e == ERR_NONE && WLog[FindW(0x3020B4u, 0)].raw == 0x1024A4u && WLog[FindW(0x3020CCu, 0)].raw == 0x1024BCu, "playback registers: REG_PLAYBACK_START 0x1024A4, REG_PLAYBACK_PLAY 0x1024BC");
    e = FT8XX_SetBacklightPWM(&Dev, 500, 20); CHECK(e == ERR_NONE && WLog[WCount - 1].raw == 0x1024C4u, "backlight at 0x1024C0 / 0x1024C4");
    e = FT8XX_TOUCH_GetTracker(&Dev, 1, NULL, NULL); CHECK(ERR_ERROR_Get(e) != ERR_NONE, "only one tracker on the FT80X"); BadFrames = 0; }
  { Chip = 4; Setup(); FT8XX_Config c = Conf80(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs();
    const double a = 0.55, b = 0.01, cc = -3.0, d = 0.02, ee = 0.30, f = 2.0; const double det = a * ee - b * d;
    const double DX[3] = { 480 * 15 / 100, 480 * 85 / 100, 480 / 2 }, DY[3] = { 272 * 15 / 100, 272 / 2, 272 * 85 / 100 };
    for (int i = 0; i < 3; i++) { const double sx = DX[i] - cc, sy = DY[i] - f; const double tx = (sx * ee - b * sy) / det, ty = (a * sy - d * sx) / det; TouchScript[3 * i + 0] = 0x80000000u; TouchScript[3 * i + 1] = 0x80000000u; TouchScript[3 * i + 2] = ((uint32_t)(tx + 0.5) << 16) | (uint32_t)(ty + 0.5); }
    TouchCount = 9; FT8XX_TouchTransform m; memset(&m, 0, sizeof m); e = FT8XX_TOUCH_Calibrate(&Dev, &c.DisplayConfig, &m); const double A = (int32_t)m.Regs.TRANSFORM_A / 65536.0, E = (int32_t)m.Regs.TRANSFORM_E / 65536.0;
    CHECK(e == ERR_NONE && fabs(A - a) < 0.01 && fabs(E - ee) < 0.01 && BadFrames == 0 && BadDL == 0, "calibration on the FT800 (REG_TOUCH_DIRECT_XY at 0x102574): A=%.4f E=%.4f (expected 0.55 0.30)", A, E);
    { int rawOk = 0; for (int i = 0; i < RCount; i++) if (RLog[i].raw == 0x102574u) ++rawOk; CHECK(rawOk > 0, "REG_TOUCH_DIRECT_XY read at the FT800 address"); } }
  { Chip = 5; Setup(); FT8XX_Config c = Conf80(); c.TouchConfig.Capacitive.UseMultiTouch = true; e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs();
    Wr32(0x30211Cu, (300u << 16) | 40u); int16_t x = 0, y = 0; e = FT8XX_TOUCH_GetPoint(&Dev, 1, &x, &y, NULL, NULL, NULL); CHECK(e == ERR_NONE && x == 300 && y == 40 && RLog[RCount - 1].raw == 0x102508u, "FT801 touch point 1: REG_CTOUCH_TOUCH1_XY at 0x102508");
    e = FT8XX_TOUCH_GetPoint(&Dev, 1, &x, &y, (uint8_t[1]){ 0 }, NULL, NULL); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "tag of the touch 1: the register does not exist on the FT80X"); BadFrames = 0; }
#ifdef FT8XX_USE_EXTERNAL_TOUCH
  { Chip = 5; Setup(); AnyCmd = true; RawCount = 0; FT8XX_Config c = ConfCap(); c.Family = FT8XX_FAMILY_FT80X; c.FclkClockFrequency = FT8XX_FCLK_DEFAULT; c.TouchConfig.TouchCtrl = FT8XX_TOUCH_EXTERNAL_TOUCH;
    c.DisplayConfig = Conf80().DisplayConfig; e = Init_FT8XX(&Dev, &c); AnyCmd = false;
    { uint32_t crc = 0xFFFFFFFFu; for (int i = 0; i < 136 && i < RawCount; i++) { for (int by = 0; by < 4; by++) { crc ^= (uint8_t)(RawWords[RawStart + i] >> (8 * by)); for (int k = 0; k < 8; k++) crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1); } } crc = ~crc;
      CHECK(e == ERR_NONE && RawCount >= 136 && crc == 0xAB1863FEu, "FT801 touch host mode: the code of 136 words is the one of AN336 section 6.7.1 (CRC-32 = 0x%08X)", (unsigned)crc); }
    ResetLogs(); AckAfterReads = 1; e = FT8XX_ETOUCH_SetPoint(&Dev, 345, 120, 2, 1, true); uint8_t id = 9, ph = 9; (void)FT8XX_ETOUCH_GetACK(&Dev, &id, &ph);
    CHECK(e == ERR_NONE && WLog[FindW(0x30210Cu, 0)].raw == 0x1024F8u && WLog[FindW(0x302118u, 0)].raw == 0x102504u && WLog[FindW(0x302114u, 0)].raw == 0x102500u && id == 2 && ph == 1, "FT801 host touch registers: X 0x1024F8, Y 0x102504, ID 0x102500, ACK 0x102538");
    { int ackRaw = 0; for (int i = 0; i < RCount; i++) if (RLog[i].raw == 0x102538u) ++ackRaw; CHECK(ackRaw > 0, "REG_EHOST_TOUCH_ACK read at 0x102538"); } }
  { Chip = 4; Setup(); FT8XX_Config c = Conf80(); c.TouchConfig.TouchCtrl = FT8XX_TOUCH_EXTERNAL_TOUCH; e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "touch host mode on a FT800 (resistive): the configuration code exists only for the FT801"); }
#endif
#ifdef FT8XX_USE_GOODIX_TOUCH
  { Chip = 5; Setup(); FT8XX_Config c = ConfCap(); c.Family = FT8XX_FAMILY_FT80X; c.FclkClockFrequency = FT8XX_FCLK_DEFAULT; c.TouchConfig.TouchCtrl = FT8XX_TOUCH_GOODIX; c.DisplayConfig = Conf80().DisplayConfig; memset(&GoodixObj, 0, sizeof GoodixObj); GoodixObj.fnGPIO_SetState = FakeGoodixSet; c.TouchConfig.Capacitive.GOODIX = &GoodixObj;
    e = Init_FT8XX(&Dev, &c); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "Goodix on the FT801: not supported"); }
#endif
  }
  UseI2C = false;
#endif

#ifdef FT8XX_I2C_DEFINED
  //-------------------------------------------------------------------------
  printf("[I2C host interface: address, clock, protocol]\n");
  UseI2C = true;
  { const uint8_t Bad[] = { 0x00, 0x3E, 0x41, 0x4F, 0x50, 0xFE };
    int bad = 0; for (size_t i = 0; i < sizeof Bad; i++) { Chip = 4; Setup(); Dev.I2Caddress = Bad[i]; FT8XX_Config c = Conf80(); e = Init_FT8XX(&Dev, &c); if (ERR_ERROR_Get(e) != ERR__I2C_INVALID_ADDRESS || SpiCalls != 0 || I2cInitCalls != 0) ++bad; }
    CHECK(bad == 0, "addresses out of 0x40 to 0x4E, or odd: ERR__I2C_INVALID_ADDRESS, nothing sent (%d wrong)", bad);
    bad = 0; for (uint8_t a = FT8XX_I2C_ADDRESS_MIN; a <= FT8XX_I2C_ADDRESS_MAX; a = (uint8_t)(a + 2)) { Chip = 4; Setup(); UsedI2C = a; Dev.I2Caddress = a; FT8XX_Config c = Conf80(); e = Init_FT8XX(&Dev, &c); if (e != ERR_NONE || BadFrames != 0) ++bad; }
    UsedI2C = 0x4A;
    CHECK(bad == 0, "the 8 addresses 0x40, 0x42 ... 0x4E work (%d wrong)", bad);
    CHECK(FT8XX_I2C_ADDRESS(0, 0, 0) == 0x40 && FT8XX_I2C_ADDRESS(0, 0, 1) == 0x42 && FT8XX_I2C_ADDRESS(0, 1, 0) == 0x44 && FT8XX_I2C_ADDRESS(1, 0, 0) == 0x48 && FT8XX_I2C_ADDRESS(1, 1, 1) == 0x4E, "FT8XX_I2C_ADDRESS(A2, A1, A0): 7-bit address 0b0100A2A1A0 shifted by one (0x23 gives 0x46, the address of the application note AN_308)");
    CHECK(FT8XX_I2C_ADDRESS(1, 0, 0) >> 1 == 0x24 && FT8XX_I2C_ADDRESS(0, 1, 1) >> 1 == 0x23, "the 7-bit addresses are 0x20 to 0x27");
    Chip = 4; Setup(); Dev.InterfaceClockSpeed = 3400001u; { FT8XX_Config c = Conf80(); e = Init_FT8XX(&Dev, &c); } CHECK(ERR_ERROR_Get(e) == ERR__I2C_FREQUENCY_ERROR && SpiCalls == 0 && I2cInitCalls == 0, "I2C clock above 3.4MHz refused, nothing sent");
    Chip = 4; Setup(); Dev.InterfaceClockSpeed = 3400000u; { FT8XX_Config c = Conf80(); e = Init_FT8XX(&Dev, &c); } CHECK(e == ERR_NONE && I2cInitCalls == 1 && I2cInitFreq == 3400000u, "I2C clock of 3.4MHz: the I2C interface is initialized once at this clock (no safe clock like the SPI), calls %d, clock %u", I2cInitCalls, (unsigned)I2cInitFreq);
    Chip = 2; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); } CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED && SpiCalls == 0 && I2cInitCalls == 0, "FT810 to FT813 family with the I2C interface: refused (SPI only), nothing sent");
    Chip = 4; Setup(); { FT8XX_Config c = Conf80(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs();
      CHECK(e == ERR_NONE && Mem[A_REG_ID] == 0x7C, "FT800 initialized over the I2C");
      const uint32_t cmds[3] = { FT8XX_NOP, FT8XX_NOP, FT8XX_NOP };                              // any display list commands
      e = FT8XX_CMD_StartUpdate(&Dev); CHECK(e == ERR_NONE && I2cOpen == 1, "StartUpdate: the I2C transaction with the address of RAM_CMD stays open (no stop)");
      e = FT8XX_CMD_SendCommands(&Dev, &cmds[0], 1); e = (e == ERR_NONE) ? FT8XX_CMD_SendCommands(&Dev, &cmds[1], 2) : e; CHECK(e == ERR_NONE && I2cOpen == 1 && BadFrames == 0, "two SendCommands in the update: the data continues the transaction (no restart, no stop)");
      e = FT8XX_CMD_EndUpdate(&Dev); CHECK(e == ERR_NONE && I2cOpen == 0 && BadFrames == 0, "EndUpdate: the stop condition is sent, then REG_CMD_WRITE is written");
      e = FT8XX_CMD_StartUpdate(&Dev); e = (e == ERR_NONE) ? FT8XX_CMD_SendCommands(&Dev, &cmds[0], 1) : e; e = (e == ERR_NONE) ? FT8XX_CMD_AbortUpdate(&Dev) : e;
      CHECK(e == ERR_NONE && I2cOpen == 0 && BadFrames == 0 && !I2cReadPending, "AbortUpdate: the stop condition is sent, the bus is free");
      e = FT8XX_CMD_SendCommands(&Dev, &cmds[0], 3); CHECK(e == ERR_NONE && I2cOpen == 0 && BadFrames == 0, "SendCommands outside an update: address, data and stop in one transaction");
      uint32_t v = 0; e = FT8XX_ReadRegister(&Dev, RegFT8XX_REG_ID, &v); CHECK(e == ERR_NONE && v == 0x7C && BadFrames == 0, "register read: the address then a restart and the data, without dummy byte (REG_ID = 0x%02X)", (unsigned)v);
      e = FT8XX_WriteRegister(&Dev, RegFT8XX_REG_PWM_DUTY, 77); v = 0; e = (e == ERR_NONE) ? FT8XX_ReadRegister(&Dev, RegFT8XX_REG_PWM_DUTY, &v) : e; CHECK(e == ERR_NONE && v == 77 && BadFrames == 0, "register write then read back over the I2C (%u)", (unsigned)v);
      ResetLogs(); const int h0 = HostCount; e = FT8XX_SendInternalCommand(&Dev, CmdFT8XX_STANDBY, 0); CHECK(e == ERR_NONE && HostCount == h0 + 1 && Host[h0].b0 == 0x41 && BadFrames == 0, "host command over the I2C: 01cccccb, parameter, 00");
      Dev.InternalConfig |= FT8XX_DMA_TRANSFER_IN_PROGRESS | FT8XX_TRANSACTION_NUMBER_SET(5); DmaResult = ERR__I2C_BUSY; DmaChecks = 0;
      e = FT8XX_CheckDMA(&Dev); CHECK(ERR_ERROR_Get(e) == ERR__I2C_BUSY && DmaChecks == 1 && DmaTxn == 5 && FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig), "DMA in progress: the status is checked with the transaction number 5 and the flag is kept while ERR__I2C_BUSY");
      DmaResult = ERR__I2C_OTHER_BUSY; e = FT8XX_CheckDMA(&Dev); CHECK(ERR_ERROR_Get(e) == ERR__I2C_OTHER_BUSY && FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig), "ERR__I2C_OTHER_BUSY: the flag is kept");
      DmaResult = ERR_NONE; e = FT8XX_CheckDMA(&Dev); CHECK(e == ERR_NONE && !FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig), "DMA finished: the flag is cleared");
      SpiFailAt = 1; e = FT8XX_WriteRegister(&Dev, RegFT8XX_REG_PWM_DUTY, 5); CHECK(ERR_ERROR_Get(e) == ERR__I2C_OTHER_BUSY, "an I2C error is returned to the caller"); }
  }
  UseI2C = false;
#endif

  //-------------------------------------------------------------------------
  printf("[display list limit]\n");
  CHECK(FT8XX_RAM_DL_SIZE == 8192 && FT8XX_DL_MAX_ENTRIES == 2048, "the display list memory is 8192 bytes: 2048 commands (the final DISPLAY included)");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { uint16_t used = 0xFFFF; eERRORRESULT fe;
    e = FT8XX_StartDisplayList(&Dev); const int n = SendDisplayListWords(100, &fe); e = FT8XX_CMD_WaitEndGPUprocess(&Dev);
    CHECK(e == ERR_NONE && n == 100 && fe == ERR_NONE && FT8XX_GetDisplayListUsage(&Dev, &used) == ERR_NONE && used == 400, "GetDisplayListUsage: 100 commands = 400 bytes (%d)", (int)used);
#ifdef CHECK_NULL_PARAM
    CHECK(ERR_ERROR_Get(FT8XX_GetDisplayListUsage(&Dev, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_GetDisplayListUsage(NULL, &used)) == ERR__PARAMETER_ERROR, "GetDisplayListUsage: NULL pointers refused");
#endif
    e = FT8XX_EndDisplayList(&Dev); e = FT8XX_SwapDisplayList(&Dev); e = FT8XX_CMD_WaitEndGPUprocess(&Dev); used = 0xFFFF;
    CHECK(e == ERR_NONE && FT8XX_GetDisplayListUsage(&Dev, &used) == ERR_NONE && used == 0, "after the swap the display list is empty (%d)", (int)used); }
  { eERRORRESULT fe; e = FT8XX_StartDisplayList(&Dev); const int n = SendDisplayListWords(2047, &fe);               // 2047 commands + DISPLAY = 2048
    const eERRORRESULT e2 = FT8XX_EndDisplayList(&Dev), e3 = FT8XX_SwapDisplayList(&Dev), e4 = FT8XX_CMD_WaitEndGPUprocess(&Dev); uint16_t used = 0;
    CHECK(n == 2047 && fe == ERR_NONE && e2 == ERR_NONE && e3 == ERR_NONE && e4 == ERR_NONE && Rd32(A_REG_CMD_READ) != 0xFFFu && Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE), "2047 commands + DISPLAY (2048): accepted, no co-processor error");
    e = FT8XX_StartDisplayList(&Dev); SendDisplayListWords(300, &fe); e = FT8XX_CMD_WaitEndGPUprocess(&Dev); e = FT8XX_GetDisplayListUsage(&Dev, &used);
    CHECK(e == ERR_NONE && used == 1200, "the next display list starts again at 0 (%d bytes for 300 commands)", (int)used); e = FT8XX_EndDisplayList(&Dev); e = FT8XX_SwapDisplayList(&Dev); e = FT8XX_CMD_WaitEndGPUprocess(&Dev); }
  { eERRORRESULT fe, e2, e3, e4; e = FT8XX_StartDisplayList(&Dev); const int n = SendDisplayListWords(2300, &fe);      // Too long
#ifdef FT8XX_CHECK_DL_OVERFLOW
    CHECK(n == 2047 && ERR_ERROR_Get(fe) == ERR__OVERFLOW, "FT8XX_CHECK_DL_OVERFLOW: the command 2048 is refused with ERR__OVERFLOW, the 2047 first ones are accepted (%d)", n);
    e2 = FT8XX_EndDisplayList(&Dev); e3 = FT8XX_SwapDisplayList(&Dev); e4 = FT8XX_CMD_WaitEndGPUprocess(&Dev);
    CHECK(e2 == ERR_NONE && e3 == ERR_NONE && e4 == ERR_NONE && Rd32(A_REG_CMD_READ) != 0xFFFu, "the frame in progress is finished with DISPLAY and SWAP (never refused): no co-processor error, no reset");
    { const int calls = SpiCalls; uint16_t used = 0; e = FT8XX_StartDisplayList(&Dev); SendDisplayListWords(5, &fe); e = FT8XX_CMD_WaitEndGPUprocess(&Dev); e = FT8XX_GetDisplayListUsage(&Dev, &used);
      CHECK(e == ERR_NONE && used == 20 && SpiCalls > calls, "the next frame is drawn normally (%d bytes)", (int)used); }
    e = FT8XX_EndDisplayList(&Dev); e = FT8XX_SwapDisplayList(&Dev); e = FT8XX_CMD_WaitEndGPUprocess(&Dev);
    { ResetLogs(); uint32_t b[100]; for (int i = 0; i < 100; i++) b[i] = FT8XX_NOP; e = FT8XX_StartDisplayList(&Dev); e = FT8XX_CMD_SendCommands(&Dev, b, 100); e = FT8XX_CMD_WaitEndGPUprocess(&Dev); CHECK(e == ERR_NONE, "setup of the update test"); }
    e = FT8XX_StartDisplayList(&Dev); e = FT8XX_CMD_StartUpdate(&Dev); { const uint32_t w = FT8XX_TAG(2); e = FT8XX_CMD_SendCommands(&Dev, &w, 1); } e = FT8XX_CMD_EndUpdate(&Dev); CHECK(e == ERR_NONE, "inside an update the check is not done (the registers cannot be read)");
    e = FT8XX_EndDisplayList(&Dev); e = FT8XX_SwapDisplayList(&Dev); e = FT8XX_CMD_WaitEndGPUprocess(&Dev);
#else
    e2 = FT8XX_EndDisplayList(&Dev); e3 = FT8XX_SwapDisplayList(&Dev); e4 = FT8XX_CMD_WaitEndGPUprocess(&Dev);
    const bool copError = (ERR_ERROR_Get(fe) == ERR__COPROCESSOR_ERROR) || (ERR_ERROR_Get(e2) == ERR__COPROCESSOR_ERROR) || (ERR_ERROR_Get(e3) == ERR__COPROCESSOR_ERROR) || (ERR_ERROR_Get(e4) == ERR__COPROCESSOR_ERROR);
    CHECK(copError, "without the check, 2300 commands: the driver reports ERR__COPROCESSOR_ERROR (%d accepted)", n);
    { uint16_t used = 0; eERRORRESULT f2; e = FT8XX_StartDisplayList(&Dev); const int m = SendDisplayListWords(5, &f2); e = FT8XX_CMD_WaitEndGPUprocess(&Dev); e = FT8XX_GetDisplayListUsage(&Dev, &used);
      CHECK(m == 5 && f2 == ERR_NONE && e == ERR_NONE && used == 20 && Rd32(A_REG_CMD_READ) != 0xFFFu, "the co-processor was reset by the driver: the next frame is drawn normally (%d bytes)", (int)used); }
    e = FT8XX_EndDisplayList(&Dev); e = FT8XX_SwapDisplayList(&Dev); e = FT8XX_CMD_WaitEndGPUprocess(&Dev);
#endif
    (void)n; (void)e2; (void)e3; (void)e4; }
  { // A co-processor in error (here by injection) while REG_CMD_DL reads 8191: the next command is not taken for an overflow, the driver resets the co-processor and reports ERR__COPROCESSOR_ERROR
    e = FT8XX_StartDisplayList(&Dev); e = FT8XX_CMD_WaitEndGPUprocess(&Dev);
    const uint32_t w = FT8XX_TAG(3); CopFail = true; e = FT8XX_CMD_SendCommands(&Dev, &w, 1); Wr32(A_REG_CMD_DL, 8191u);
    const eERRORRESULT e1 = FT8XX_CMD_SendCommands(&Dev, &w, 1);
    CHECK(ERR_ERROR_Get(e1) == ERR__COPROCESSOR_ERROR && Rd32(A_REG_CMD_READ) == 0 && Rd32(A_REG_CMD_WRITE) == 0, "co-processor in error with a full display list register: ERR__COPROCESSOR_ERROR and reset, not ERR__OVERFLOW");
    e = FT8XX_StartDisplayList(&Dev); e = FT8XX_CMD_WaitEndGPUprocess(&Dev); e = FT8XX_EndDisplayList(&Dev); e = FT8XX_SwapDisplayList(&Dev); e = FT8XX_CMD_WaitEndGPUprocess(&Dev); }

  //-------------------------------------------------------------------------
  printf("[memory, display list, snapshot, timeout, error callback]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { uint8_t src[200], dst[200]; for (int i = 0; i < 200; i++) src[i] = (uint8_t)(i * 7 + 3);
    int calls = SpiCalls; e = FT8XX_WriteMemory(&Dev, 0x1000, src, 200);
    CHECK(e == ERR_NONE && memcmp(&Mem[0x1000], src, 200) == 0 && SpiCalls - calls == 4, "WriteMemory: 200 bytes in the RAM_G, 4 transactions of at most %d bytes (%d)", (int)FT8XX_MEMORY_CHUNK_SIZE, SpiCalls - calls);
    calls = SpiCalls; memset(dst, 0, sizeof dst); e = FT8XX_ReadMemory(&Dev, 0x1000, dst, 200);
    CHECK(e == ERR_NONE && memcmp(dst, src, 200) == 0 && SpiCalls - calls == 4, "ReadMemory: the same 200 bytes in 4 transactions (%d)", SpiCalls - calls);
    e = FT8XX_ReadMemory(&Dev, 0x1003, dst, 5); CHECK(e == ERR_NONE && memcmp(dst, &src[3], 5) == 0, "ReadMemory: unaligned address and size");
    e = FT8XX_WriteMemory(&Dev, 0x1000, src, 0); CHECK(e == ERR_NONE, "WriteMemory: zero bytes is not an error");
    e = FT8XX_WriteMemory(&Dev, 0x30A000u, src, 4); CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR, "WriteMemory: address after the last memory refused");
    e = FT8XX_ReadMemory(&Dev, 0x309FFEu, dst, 4); CHECK(ERR_ERROR_Get(e) == ERR__PARAMETER_ERROR, "ReadMemory: a range that goes after the last memory is refused");
    e = FT8XX_CMD_StartUpdate(&Dev); e = FT8XX_WriteMemory(&Dev, 0x1000, src, 4); CHECK(ERR_ERROR_Get(e) == ERR__NOT_AVAILABLE, "WriteMemory: not available during an update"); e = FT8XX_CMD_EndUpdate(&Dev);
#ifdef CHECK_NULL_PARAM
    CHECK(ERR_ERROR_Get(FT8XX_WriteMemory(&Dev, 0x1000, NULL, 4)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_ReadMemory(NULL, 0x1000, dst, 4)) == ERR__PARAMETER_ERROR, "memory functions: NULL pointers refused");
#endif
    const uint32_t sub[3] = { FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS), FT8XX_END, FT8XX_RETURN };
    e = FT8XX_WriteDisplayList(&Dev, 2045, sub, 3);
    CHECK(e == ERR_NONE && Rd32(0x300000u + 2045u * 4u) == sub[0] && Rd32(0x300000u + 2047u * 4u) == sub[2], "WriteDisplayList: 3 commands at the end of RAM_DL (offset 2045 = the CALL value)");
    e = FT8XX_WriteDisplayList(&Dev, 2046, sub, 3); CHECK(ERR_ERROR_Get(e) == ERR__OUT_OF_RANGE, "WriteDisplayList: beyond the 2048 commands refused");
    e = FT8XX_Snapshot(&Dev, 7, 0x44800u, 10, 20, 300, 100); const int sn = FindCop(0x37, 0);
    CHECK(e == ERR_NONE && sn >= 0 && CopLog[sn].a[0] == 7 && CopLog[sn].a[1] == 0x44800u && CopLog[sn].a[2] == (10u | (20u << 16)) && CopLog[sn].a[3] == (300u | (100u << 16)) && Rd32(A_REG_CMD_READ) == Rd32(A_REG_CMD_WRITE), "Snapshot: CMD_SNAPSHOT2(format, address, x/y, width/height), executed when it returns");
    { const uint32_t w = FT8XX_NOP; CopStall = true; e = FT8XX_CMD_SendCommands(&Dev, &w, 1); const uint64_t t0 = NowUs; e = FT8XX_CMD_WaitEndGPUprocessTimeout(&Dev, 5);
      CHECK(ERR_ERROR_Get(e) == ERR__DEVICE_TIMEOUT && NowUs - t0 < 50000u, "WaitEndGPUprocessTimeout(5 ms): the timeout of the call is used (%u us)", (unsigned)(NowUs - t0));
      CopStall = false; e = FT8XX_CMD_WaitEndGPUprocessTimeout(&Dev, 5000); CHECK(e == ERR_NONE, "WaitEndGPUprocessTimeout: the commands are executed"); }
    { const uint32_t w = FT8XX_NOP; Dev.fnCoprocessorError = CopErrorCb; CbCount = 0; CbDev = NULL; CopFail = true; e = FT8XX_CMD_SendCommands(&Dev, &w, 1); const eERRORRESULT e2 = FT8XX_CMD_WaitEndGPUprocess(&Dev);
      CHECK((ERR_ERROR_Get(e) == ERR__COPROCESSOR_ERROR || ERR_ERROR_Get(e2) == ERR__COPROCESSOR_ERROR) && CbCount == 1 && CbDev == &Dev && Rd32(A_REG_CMD_READ) == 0, "co-processor error: the callback is called once with the device, after the reset (%d)", CbCount);
      Dev.fnCoprocessorError = NULL; e = FT8XX_CMD_SendCommands(&Dev, &w, 1); e = FT8XX_CMD_WaitEndGPUprocess(&Dev); CHECK(e == ERR_NONE && CbCount == 1, "no callback set: nothing is called"); }
  }
#ifdef FT8XX_USE_FT80X
  { Chip = 4; Setup(); { FT8XX_Config c = Conf80(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
    const uint32_t sub[2] = { FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS), FT8XX_RETURN }; uint8_t back[8];
    e = FT8XX_WriteDisplayList(&Dev, 10, sub, 2); e = FT8XX_ReadMemory(&Dev, 0x300000u + 40u, back, 8);
    CHECK(e == ERR_NONE && memcmp(back, sub, 8) == 0, "FT800: RAM_DL written and read back through the address translation");
    e = FT8XX_Snapshot(&Dev, 7, 0x1000u, 0, 0, 10, 10); CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "FT800: CMD_SNAPSHOT2 is a FT81X command, refused"); }
#endif
  { Chip = 3; Setup(); FT8XX_Config c = ConfCap(); e = Init_FT8XX(&Dev, &c);
    CHECK(e == ERR_NONE && (Rd32(0x302168u) & 0x8u) == 0 && (Rd32(0x302168u) & 0x8000u) == 0, "capacitive touch, default: the vendor bit 3 is 0 = FocalTech, the reset value (%04X)", (unsigned)Rd32(0x302168u));
    c.TouchConfig.Capacitive.Azoteq = true; e = FT8XX_TOUCH_Configuration(&Dev, &c.TouchConfig); CHECK(e == ERR_NONE && (Rd32(0x302168u) & 0x8u) == 0x8u, "Capacitive.Azoteq = true: the vendor bit 3 is 1 (%04X)", (unsigned)Rd32(0x302168u));
#ifdef FT8XX_USE_FOCALTECH_TOUCH
    c.TouchConfig.TouchCtrl = FT8XX_TOUCH_FOCALTECH_FT6XX6; e = FT8XX_TOUCH_Configuration(&Dev, &c.TouchConfig); CHECK(e == ERR_NONE && (Rd32(0x302168u) & 0x8u) == 0, "FocalTech FT6xx6: the vendor bit stays 0 whatever Azoteq says");
#endif
  }
#ifdef FT8XX_USE_WIDGETS
  //-------------------------------------------------------------------------
  printf("[widgets and matrix]\n");
  Chip = 3; Setup(); { FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c); Flush(); ResetLogs(); }
  { e = FT8XX_SetForeColor(&Dev, 1, 2, 3); e = FT8XX_SetBackColor(&Dev, 4, 5, 6); e = FT8XX_SetGradientColor(&Dev, 7, 8, 9); Flush();
    int f = FindCop(0x0A, 0), g = FindCop(0x09, 0), h = FindCop(0x34, 0);
    CHECK(f >= 0 && g >= 0 && h >= 0 && CopLog[f].a[0] == 0x010203u && CopLog[g].a[0] == 0x040506u && CopLog[h].a[0] == 0x070809u, "CMD_FGCOLOR, CMD_BGCOLOR and CMD_GRADCOLOR: 0xRRGGBB"); }
  { ResetLogs(); e = FT8XX_DrawButton(&Dev, 10, -20, 100, 50, 28, FT8XX_OPT_FLAT, "OK %d", 7); Flush(); const int i = FindCop(0x0D, 0);
    CHECK(e == ERR_NONE && i >= 0 && CopLog[i].a[0] == (10u | (0xFFECu << 16)) && CopLog[i].a[1] == (100u | (50u << 16)) && CopLog[i].a[2] == (28u | (256u << 16)) && strcmp(CopLog[i].text, "OK 7") == 0 && CopLog[i].words == 4 + 2, "CMD_BUTTON(x, y, w, h, font, options, label): the label is formatted, the zero and its padding follow (%d words)", CopLog[i].words); }
  { ResetLogs(); e = FT8XX_DrawButton(&Dev, 0, 0, 10, 10, 31, 0, ""); Flush(); const int i = FindCop(0x0D, 0); CHECK(e == ERR_NONE && i >= 0 && CopLog[i].text[0] == 0 && CopLog[i].words == 4 + 1, "an empty label is a lone zero word"); }
  { ResetLogs(); e = FT8XX_DrawToggle(&Dev, 5, 6, 80, 27, 0, 65535, "off", "on"); Flush(); const int i = FindCop(0x12, 0);
    CHECK(e == ERR_NONE && i >= 0 && CopLog[i].a[0] == (5u | (6u << 16)) && CopLog[i].a[1] == (80u | (27u << 16)) && CopLog[i].a[2] == (0u | (65535u << 16)) && strcmp(CopLog[i].text, "off\xFF" "on") == 0, "CMD_TOGGLE(x, y, w, font, options, state, labels): the labels are separated by 0xFF"); }
  { ResetLogs(); e = FT8XX_DrawKeys(&Dev, 1, 2, 300, 40, 26, FT8XX_OPT_3D | 'a', "qwerty"); Flush(); const int i = FindCop(0x0E, 0);
    CHECK(e == ERR_NONE && i >= 0 && CopLog[i].a[1] == (300u | (40u << 16)) && CopLog[i].a[2] == (26u | ((uint32_t)'a' << 16)) && strcmp(CopLog[i].text, "qwerty") == 0, "CMD_KEYS: the keys, the pressed key in the low bits of the options"); }
  { ResetLogs(); e = FT8XX_DrawGauge(&Dev, 100, 200, 90, 0x2000, 5, 4, 30, 100); e = FT8XX_DrawClock(&Dev, 1, 2, 50, 0, 10, 20, 30, 400); e = FT8XX_DrawDial(&Dev, 3, 4, 60, 256, 40000); Flush();
    const int g = FindCop(0x13, 0), c = FindCop(0x14, 0), d = FindCop(0x2D, 0);
    CHECK(g >= 0 && CopLog[g].a[0] == (100u | (200u << 16)) && CopLog[g].a[1] == (90u | (0x2000u << 16)) && CopLog[g].a[2] == (5u | (4u << 16)) && CopLog[g].a[3] == (30u | (100u << 16)), "CMD_GAUGE(x, y, r, options, major, minor, value, range)");
    CHECK(c >= 0 && CopLog[c].a[2] == (10u | (20u << 16)) && CopLog[c].a[3] == (30u | (400u << 16)), "CMD_CLOCK: hours / minutes, seconds / milliseconds");
    CHECK(d >= 0 && CopLog[d].a[1] == (60u | (256u << 16)) && CopLog[d].a[2] == 40000u, "CMD_DIAL(x, y, r, options, value)"); }
  { ResetLogs(); e = FT8XX_DrawSlider(&Dev, 1, 2, 300, 20, 0, 123, 70000); e = FT8XX_DrawProgress(&Dev, 3, 4, 200, 10, 256, 50, 100); e = FT8XX_DrawScrollbar(&Dev, 5, 6, 20, 200, 0, 10, 40, 100); Flush();
    const int s = FindCop(0x10, 0), p = FindCop(0x0F, 0), b = FindCop(0x11, 0);
    CHECK(s >= 0 && CopLog[s].a[2] == (0u | (123u << 16)) && CopLog[s].a[3] == 70000u, "CMD_SLIDER: options / value, then the 32-bit range");
    CHECK(p >= 0 && CopLog[p].a[2] == (256u | (50u << 16)) && CopLog[p].a[3] == 100u, "CMD_PROGRESS: options / value, range");
    CHECK(b >= 0 && CopLog[b].a[2] == (0u | (10u << 16)) && CopLog[b].a[3] == (40u | (100u << 16)), "CMD_SCROLLBAR: options / value, size / range"); }
  { ResetLogs(); e = FT8XX_DrawNumber(&Dev, 7, 8, 30, FT8XX_OPT_SIGNED, -5); e = FT8XX_DrawGradient(&Dev, 1, 2, 0x112233u, 300, 400, 0x445566u); e = FT8XX_DrawSpinner(&Dev, 400, 240, 2, 1); Flush();
    const int n = FindCop(0x2E, 0), g = FindCop(0x0B, 0), sp = FindCop(0x16, 0);
    CHECK(n >= 0 && CopLog[n].a[1] == (30u | (256u << 16)) && CopLog[n].a[2] == 0xFFFFFFFBu, "CMD_NUMBER: a signed number is sent as 32 bits");
    CHECK(g >= 0 && CopLog[g].a[0] == (1u | (2u << 16)) && CopLog[g].a[1] == 0x112233u && CopLog[g].a[2] == (300u | (400u << 16)) && CopLog[g].a[3] == 0x445566u, "CMD_GRADIENT(x0, y0, rgb0, x1, y1, rgb1)");
    CHECK(sp >= 0 && CopLog[sp].a[0] == (400u | (240u << 16)) && CopLog[sp].a[1] == (2u | (1u << 16)), "CMD_SPINNER(x, y, style, scale)"); }
  { ResetLogs(); e = FT8XX_MatrixLoadIdentity(&Dev); e = FT8XX_MatrixScale(&Dev, 131072, -65536); e = FT8XX_MatrixRotate(&Dev, 16384); e = FT8XX_MatrixTranslate(&Dev, 65536, -131072); e = FT8XX_MatrixSet(&Dev); Flush();
    const int l = FindCop(0x26, 0), sc = FindCop(0x28, 0), r = FindCop(0x29, 0), t = FindCop(0x27, 0), sm = FindCop(0x2A, 0);
    CHECK(l >= 0 && sc > l && CopLog[sc].a[0] == 131072u && CopLog[sc].a[1] == 0xFFFF0000u && r > sc && CopLog[r].a[0] == 16384u && t > r && CopLog[t].a[0] == 65536u && CopLog[t].a[1] == 0xFFFE0000u && sm > t, "CMD_LOADIDENTITY, CMD_SCALE, CMD_ROTATE, CMD_TRANSLATE, CMD_SETMATRIX in order, 16.16 values"); }
  { ResetLogs(); e = FT8XX_DrawNumber(&Dev, 1, 2, 33, 0, 5); Flush(); const int rf = FindCop(0x3F, 0), n = FindCop(0x2E, 0);
    CHECK(e == ERR_NONE && rf >= 0 && n > rf && CopLog[rf].a[0] == 15 && CopLog[rf].a[1] == 33 && (CopLog[n].a[1] & 0xFFFFu) == 15, "a ROM font (33) is loaded in the handle 15 before the widget"); }
  { char big[400]; memset(big, 'x', sizeof big); big[399] = 0; ResetLogs(); e = FT8XX_DrawButton(&Dev, 0, 0, 10, 10, 31, 0, "%s", big); Flush(); const int i = FindCop(0x0D, 0);
    CHECK(ERR_ERROR_Get(e) == ERR__DATA_TRUNCATED && i >= 0 && strlen(CopLog[i].text) == FT8XX_TEXT_BUFFER_SIZE_ALIGNED - 1 && Rd32(A_REG_CMD_READ) != 0xFFFu, "a label longer than the buffer is cut: ERR__DATA_TRUNCATED after the command was sent (%d characters)", (int)strlen(CopLog[i].text)); }
#ifdef CHECK_NULL_PARAM
  CHECK(ERR_ERROR_Get(FT8XX_DrawButton(&Dev, 0, 0, 1, 1, 31, 0, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_DrawKeys(&Dev, 0, 0, 1, 1, 31, 0, NULL)) == ERR__PARAMETER_ERROR && ERR_ERROR_Get(FT8XX_DrawToggle(&Dev, 0, 0, 1, 31, 0, 0, "a", NULL)) == ERR__PARAMETER_ERROR, "widgets with a text: NULL pointers refused");
#endif
#endif
  //-------------------------------------------------------------------------
  printf("[co-processor memory commands]\n");
  Chip = 3; UseI2C = false; TestCopMemory(ERR__SPI_BUSY);
#ifdef FT8XX_I2C_DEFINED
  printf("[co-processor memory commands over I2C, FT80X]\n");
  Chip = 4; UseI2C = true; TestCopMemory(ERR__I2C_BUSY); UseI2C = false;
#endif

  //-------------------------------------------------------------------------
  printf("[inflate]\n");
  Chip = 3; UseI2C = false; TestInflate(ERR__SPI_BUSY);
  printf("[video]\n");
  Chip = 3; UseI2C = false; TestVideo();
#ifdef FT8XX_I2C_DEFINED
  printf("[inflate over I2C, FT80X]\n");
  Chip = 4; UseI2C = true; TestInflate(ERR__I2C_BUSY);
  { DmaStart(false); const int calls = SpiCalls; const uint32_t w0 = Rd32(A_REG_CMD_WRITE);
    CHECK(ERR_ERROR_Get(FT8XX_PlayVideo(&Dev, FT8XX_PLAYVIDEO_OPT_NOTEAR, Stream, 8)) == ERR__NOT_SUPPORTED && ERR_ERROR_Get(FT8XX_VideoStart(&Dev, false)) == ERR__NOT_SUPPORTED && ERR_ERROR_Get(FT8XX_VideoFrame(&Dev, 0, 0x100, NULL)) == ERR__NOT_SUPPORTED
          && Rd32(A_REG_CMD_WRITE) == w0 && SpiCalls == calls, "FT80X: no video"); }
  UseI2C = false;
#endif

  //-------------------------------------------------------------------------
  printf("[other commands]\n");
  Chip = 3; UseI2C = false; TestOtherCommands();
#ifdef FT8XX_I2C_DEFINED
  { Chip = 4; UseI2C = true; DmaStart(false); const uint32_t w0 = Rd32(A_REG_CMD_WRITE);
    CHECK(ERR_ERROR_Get(FT8XX_SetFont2(&Dev, 1, 0, 0)) == ERR__NOT_SUPPORTED && ERR_ERROR_Get(FT8XX_SetBitmap(&Dev, 0, FT8XX_BMP_FORMAT_L8, 1, 1)) == ERR__NOT_SUPPORTED && Rd32(A_REG_CMD_WRITE) == w0
#ifdef FT8XX_USE_WIDGETS
          && ERR_ERROR_Get(FT8XX_SetBase(&Dev, 10)) == ERR__NOT_SUPPORTED && ERR_ERROR_Get(FT8XX_SetScratch(&Dev, 1)) == ERR__NOT_SUPPORTED
#endif
          , "FT80X: SetFont2, SetBitmap, SetBase, SetScratch are not supported");
    eERRORRESULT x = FT8XX_SetFont(&Dev, 3, 0x1000); x = (x == ERR_NONE) ? FT8XX_ColdStart(&Dev) : x; Flush(); CHECK(x == ERR_NONE && FindCop(0x2B, 0) >= 0 && FindCop(0x32, 0) >= 0 && FindCop(0x39, 0) < 0, "FT80X: SetFont and ColdStart work (no media FIFO to configure)");
    UseI2C = false; }
#endif

  //-------------------------------------------------------------------------
  printf("[DMA]\n");
  Chip = 2; UseI2C = false; TestDMA(ERR__SPI_BUSY, ERR__SPI_OTHER_BUSY);
#ifdef FT8XX_I2C_DEFINED
  printf("[DMA over I2C]\n");
  Chip = 4; UseI2C = true; TestDMA(ERR__I2C_BUSY, ERR__I2C_OTHER_BUSY); UseI2C = false;
#endif

  CHECK(BadPtr == 0, "the interface functions (init and transfer, SPI and I2C) always receive their own interface descriptor (%d mistakes)", BadPtr);
  (void)UseI2C;
  printf("\n%s (%d failure%s)\n", Fails ? "FAILED" : "ALL PASSED", Fails, Fails > 1 ? "s" : "");
  return Fails != 0;
}
