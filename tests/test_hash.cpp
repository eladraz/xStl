/*
 * Copyright (c) 2008-2026, Integrity Project Ltd. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * Redistributions of source code must retain the above copyright notice,
 * this list of conditions and the following disclaimer.
 *
 * Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * Neither the name of the Integrity Project nor the names of its contributors
 * may be used to endorse or promote products derived from this software
 * without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE
 */

/*
 * test_hash.cpp
 *
 * Test the template cHash class.
 *
 * Author: Elad Raz <e@eladraz.com>
 */
#include "xStl/types.h"
#include "xStl/data/hash.h"
#include "xStl/data/string.h"
#include "xStl/os/os.h"
#include "xStl/stream/ioStream.h"
#include "tests.h"


// For the constructor and destructor test
// Copy constructor and operator=.
enum ActionList {
    EMPTY,
    CONSTRUCTOR,
    DESTRUCTOR,
    COPYCONSTRUCTOR,
    OPERATOREQUAL
};

static unsigned int lastAction = EMPTY;
static unsigned int constructorCounter = 0;
static unsigned int destructorCounter = 0;
static unsigned int lastPutValue = 0;
class TESTOBJECT
{
public:
    TESTOBJECT()  {
        lastAction = CONSTRUCTOR; constructorCounter++; m_global = lastPutValue;
    }
    ~TESTOBJECT() { lastAction = DESTRUCTOR; destructorCounter++; }
    TESTOBJECT(const TESTOBJECT& other) { UNUSED_PARAM(other); lastAction = COPYCONSTRUCTOR; }
    TESTOBJECT& operator=(const TESTOBJECT& other) { UNUSED_PARAM(other); lastAction = OPERATOREQUAL; return *this; }

    unsigned int m_global;
};


// Value which counts its copies, to prove that growing does not copy
static unsigned int countedCopies = 0;
class CountedValue
{
public:
    CountedValue(uint v = 0) : m_value(v) {}
    CountedValue(const CountedValue& other) : m_value(other.m_value)
    { countedCopies++; }
    CountedValue& operator=(const CountedValue& other)
    { m_value = other.m_value; countedCopies++; return *this; }
    uint m_value;
};
// Key type which counts its copies
static unsigned int countedKeyCopies = 0;
class CountedKey
{
public:
    CountedKey(uint v = 0) : m_value(v) {}
    CountedKey(const CountedKey& other) : m_value(other.m_value)
    { countedKeyCopies++; }
    CountedKey& operator=(const CountedKey& other)
    { m_value = other.m_value; countedKeyCopies++; return *this; }
    bool operator==(const CountedKey& other) const
    { return m_value == other.m_value; }
    uint m_value;
};
uint cHashFunction(const CountedKey& index, uint range)
{
    return index.m_value % range;
}

// The keys() order of the pre-X31 implementation (256 cells, no growth),
// generated once from the old code: keys (i * 7919) mod 100003, i = 0..199.
static const uint32 expectedUintOrder[200] = {
    0, 5888, 11776, 17664, 23552, 29440, 35328, 41216, 58377, 64265, 70153,
    76041, 81929, 87817, 93705, 3857, 9745, 15633, 21521, 27409, 33297, 50458,
    56346, 62234, 68122, 74010, 79898, 85786, 1826, 7714, 13602, 19490, 25378,
    42539, 48427, 54315, 60203, 66091, 71979, 77867, 5683, 11571, 17459,
    95028, 34620, 40508, 46396, 52284, 58172, 64060, 69948, 75836, 3652, 9540,
    87109, 92997, 98885, 26701, 32589, 38477, 44365, 50253, 56141, 62029,
    67917, 1621, 79190, 85078, 90966, 96854, 18782, 24670, 30558, 36446,
    42334, 48222, 54110, 59998, 71271, 77159, 83047, 88935, 94823, 10863,
    16751, 22639, 28527, 34415, 40303, 46191, 52079, 63352, 69240, 75128,
    81016, 86904, 92792, 98680, 2944, 8832, 14720, 20608, 26496, 32384, 38272,
    44160, 55433, 61321, 67209, 73097, 78985, 84873, 90761, 96649, 913, 6801,
    12689, 18577, 24465, 30353, 36241, 47514, 53402, 59290, 65178, 71066,
    76954, 82842, 88730, 4770, 10658, 16546, 22434, 28322, 39595, 45483,
    51371, 57259, 63147, 69035, 74923, 80811, 2739, 8627, 14515, 20403, 97972,
    31676, 37564, 43452, 49340, 55228, 61116, 67004, 72892, 708, 6596, 12484,
    90053, 95941, 23757, 29645, 35533, 41421, 47309, 53197, 59085, 64973,
    4565, 82134, 88022, 93910, 99798, 15838, 21726, 27614, 33502, 39390,
    45278, 51166, 57054, 74215, 80103, 85991, 91879, 97767, 7919, 13807,
    19695, 25583, 31471, 37359, 43247, 49135, 66296, 72184, 78072, 83960,
    89848, 95736,
};
// keys() of a table grown from 256 to 1024 cells by 600 appends of the keys
// (i * 7919) mod 100003: bucket-major, insertion order inside a cell
static const uint32 expectedGrownOrder[600] = {
    0, 23552, 47104, 70656, 94208, 10248, 33800, 57352, 58377, 81929, 21521,
    45073, 68625, 92177, 8217, 31769, 55321, 56346, 79898, 19490, 43042,
    66594, 90146, 6186, 29738, 53290, 54315, 77867, 17459, 41011, 64563,
    88115, 4155, 27707, 52284, 75836, 99388, 15428, 38980, 62532, 86084,
    87109, 2124, 25676, 26701, 50253, 73805, 97357, 13397, 36949, 60501,
    84053, 85078, 93, 23645, 24670, 48222, 71774, 95326, 11366, 34918, 58470,
    82022, 83047, 21614, 22639, 46191, 69743, 93295, 9335, 32887, 56439,
    79991, 81016, 19583, 20608, 44160, 67712, 91264, 7304, 30856, 54408,
    55433, 78985, 18577, 42129, 65681, 89233, 5273, 28825, 52377, 53402,
    76954, 16546, 40098, 63650, 87202, 3242, 26794, 50346, 51371, 74923,
    98475, 14515, 38067, 61619, 85171, 1211, 24763, 48315, 49340, 72892,
    96444, 12484, 36036, 59588, 83140, 22732, 23757, 47309, 70861, 94413,
    10453, 34005, 57557, 81109, 82134, 20701, 21726, 45278, 68830, 92382,
    8422, 31974, 55526, 79078, 80103, 18670, 19695, 43247, 66799, 90351, 6391,
    29943, 53495, 77047, 78072, 16639, 17664, 41216, 64768, 88320, 4360,
    27912, 51464, 76041, 99593, 15633, 39185, 62737, 86289, 2329, 25881,
    49433, 50458, 74010, 97562, 13602, 37154, 60706, 84258, 298, 23850, 47402,
    48427, 71979, 95531, 11571, 35123, 58675, 82227, 21819, 45371, 46396,
    69948, 93500, 9540, 33092, 56644, 80196, 19788, 43340, 44365, 67917,
    91469, 7509, 31061, 54613, 78165, 79190, 17757, 18782, 42334, 65886,
    89438, 5478, 29030, 52582, 76134, 77159, 15726, 16751, 40303, 63855,
    87407, 3447, 26999, 50551, 74103, 75128, 98680, 13695, 14720, 38272,
    61824, 85376, 1416, 24968, 48520, 72072, 73097, 96649, 11664, 12689,
    36241, 59793, 83345, 22937, 46489, 47514, 71066, 94618, 10658, 34210,
    57762, 81314, 20906, 44458, 45483, 69035, 92587, 8627, 32179, 55731,
    79283, 18875, 42427, 43452, 67004, 90556, 6596, 30148, 53700, 77252,
    16844, 40396, 41421, 64973, 88525, 4565, 28117, 51669, 75221, 99798,
    14813, 15838, 39390, 62942, 86494, 2534, 26086, 49638, 73190, 74215,
    97767, 12782, 13807, 37359, 60911, 84463, 503, 24055, 47607, 71159, 72184,
    95736, 10751, 11776, 35328, 58880, 82432, 22024, 45576, 69128, 70153,
    93705, 8720, 9745, 33297, 56849, 80401, 19993, 43545, 68122, 91674, 7714,
    31266, 54818, 78370, 17962, 41514, 42539, 66091, 89643, 5683, 29235,
    52787, 76339, 99891, 15931, 39483, 40508, 64060, 87612, 3652, 27204,
    50756, 74308, 97860, 98885, 13900, 37452, 38477, 62029, 85581, 1621,
    25173, 48725, 72277, 95829, 96854, 11869, 35421, 36446, 59998, 83550,
    23142, 46694, 70246, 71271, 94823, 9838, 10863, 34415, 57967, 81519,
    21111, 44663, 68215, 69240, 92792, 7807, 8832, 32384, 55936, 79488, 19080,
    42632, 66184, 67209, 90761, 5776, 6801, 30353, 53905, 77457, 17049, 40601,
    64153, 65178, 88730, 3745, 4770, 28322, 51874, 75426, 98978, 15018, 38570,
    39595, 63147, 86699, 2739, 26291, 49843, 73395, 96947, 97972, 12987,
    36539, 37564, 61116, 84668, 708, 24260, 47812, 71364, 94916, 95941, 10956,
    34508, 35533, 59085, 82637, 22229, 45781, 69333, 92885, 93910, 8925,
    32477, 33502, 57054, 80606, 20198, 43750, 67302, 91879, 6894, 7919, 31471,
    55023, 78575, 18167, 41719, 65271, 66296, 89848, 4863, 5888, 29440, 52992,
    76544, 16136, 39688, 63240, 64265, 87817, 2832, 3857, 27409, 50961, 74513,
    98065, 14105, 37657, 61209, 62234, 85786, 801, 1826, 25378, 48930, 72482,
    96034, 12074, 35626, 60203, 83755, 23347, 46899, 70451, 94003, 95028,
    10043, 33595, 34620, 58172, 81724, 21316, 44868, 68420, 91972, 92997,
    8012, 31564, 32589, 56141, 79693, 19285, 42837, 66389, 89941, 90966, 5981,
    29533, 30558, 54110, 77662, 17254, 40806, 64358, 87910, 88935, 3950,
    27502, 28527, 52079, 75631, 99183, 15223, 38775, 62327, 63352, 86904,
    1919, 2944, 26496, 50048, 73600, 97152, 13192, 36744, 60296, 61321, 84873,
    913, 24465, 48017, 71569, 95121, 11161, 34713, 58265, 59290, 82842, 22434,
    45986, 69538, 93090, 9130, 32682, 56234, 57259, 80811, 20403, 43955,
    67507, 91059, 7099, 30651, 31676, 55228, 78780, 18372, 41924, 65476,
    89028, 90053, 5068, 28620, 29645, 53197, 76749, 16341, 39893, 63445,
    86997, 88022, 3037, 26589, 27614, 51166, 74718, 98270, 14310, 37862,
    61414, 84966, 85991, 1006, 24558, 25583, 49135, 72687, 96239, 12279,
    35831, 59383, 83960,
};
// Same for cString keys "key<i*13>", i = 0..39
static const char* expectedStringOrder[40] = {
    "key0", "key13", "key52", "key26", "key91", "key65", "key39", "key78",
    "key130", "key104", "key221", "key312", "key403", "key143", "key260",
    "key117", "key234", "key351", "key208", "key325", "key442", "key182",
    "key416", "key156", "key273", "key390", "key507", "key247", "key364",
    "key481", "key338", "key455", "key195", "key429", "key169", "key286",
    "key377", "key494", "key468", "key299",
};

class cTestHash : public cTestObject
{
private:
    void reset_testhash()
    {
        lastAction = EMPTY;
        constructorCounter = 0;
        destructorCounter = 0;
    }
    void test_reset_testhash()
    {
        TESTS_ASSERT_EQUAL(constructorCounter, 0);
        TESTS_ASSERT_EQUAL(destructorCounter, 0);
        TESTS_ASSERT_EQUAL(lastAction, EMPTY);
    }

public:
    // Make sure that all object constructor and destructor are called.
    void test_hash()
    {
        cHash<cString, cString> hash;

        // Test exception for a non-existent value
        TESTS_EXCEPTION(hash["First"] = "1");
        TESTS_EXCEPTION(hash[""] = "1");
        TESTS_EXCEPTION(hash["Temp"] = "1");

        // Add some values
        hash.append("First", "1");
        hash.append("Second", "2");
        hash.append("Third", "3");

        TESTS_ASSERT(!hash.hasKey("FIRST"));
        TESTS_ASSERT(!hash.hasKey("temp"));
        TESTS_ASSERT(!hash.hasKey("Thrid"));

        TESTS_ASSERT(hash.hasKey("First"));
        TESTS_ASSERT(hash.hasKey("Second"));
        TESTS_ASSERT(hash.hasKey("Third"));

        TESTS_ASSERT_EQUAL(hash["First"], "1");
    };


    // The keys() order of a table which never grows is the old one
    void test_oldOrder()
    {
        cHash<uint32, uint32> hash;
        for (uint32 i = 0; i < 200; i++)
        {
            hash.append((i * 7919u) % 100003u, i);
        }
        cList<uint32> k = hash.keys();
        TESTS_ASSERT_EQUAL(k.length(), 200);
        uint n = 0;
        for (cList<uint32>::iterator j = k.begin(); j != k.end(); j++, n++)
        {
            TESTS_ASSERT_EQUAL(*j, expectedUintOrder[n]);
        }

        cHash<cString, uint32> shash;
        for (uint32 i = 0; i < 40; i++)
        {
            cString key = cString("key") + cString((uint32)(i * 13));
            shash.append(key, i);
        }
        cList<cString> sk = shash.keys();
        TESTS_ASSERT_EQUAL(sk.length(), 40);
        n = 0;
        for (cList<cString>::iterator j = sk.begin(); j != sk.end(); j++, n++)
        {
            TESTS_ASSERT(*j == cString(expectedStringOrder[n]));
        }
    }

    void test_grownOrder()
    {
        cHash<uint32, uint32> hash;
        for (uint32 i = 0; i < 600; i++)
        {
            hash.append((i * 7919u) % 100003u, i);
        }
        cList<uint32> k = hash.keys();
        TESTS_ASSERT_EQUAL(k.length(), 600);
        uint n = 0;
        for (cList<uint32>::iterator j = k.begin(); j != k.end(); j++, n++)
        {
            TESTS_ASSERT_EQUAL(*j, expectedGrownOrder[n]);
        }
    }

    void test_lookup()
    {
        cHash<float, int> positive(7), negative(0);
        positive.append(0.0f, 1);
        negative.append(-0.0f, 1);
        TESTS_ASSERT(positive.hasKey(-0.0f));
        TESTS_ASSERT(positive == negative);
        cHash<uint32, uint32> hash;
        TESTS_ASSERT(hash.isEmpty());
        TESTS_ASSERT_EQUAL(hash.getSize(), 0);
        TESTS_ASSERT(hash.lookup(5) == NULL);
        hash.append(5, 50);
        hash.append(261, 2610);
        TESTS_ASSERT(!hash.isEmpty());
        TESTS_ASSERT_EQUAL(hash.getSize(), 2);
        uint32* v = hash.lookup(261);
        TESTS_ASSERT(v != NULL);
        TESTS_ASSERT_EQUAL(*v, 2610);
        *v = 7;
        TESTS_ASSERT_EQUAL(hash[261], 7);
        const cHash<uint32, uint32>& chash = hash;
        TESTS_ASSERT_EQUAL(*chash.lookup(5), 50);
        TESTS_ASSERT(chash.lookup(6) == NULL);
        TESTS_EXCEPTION(hash.append(5, 1));
        TESTS_EXCEPTION(hash.remove(6));
        hash.remove(5);
        TESTS_ASSERT_EQUAL(hash.getSize(), 1);
        TESTS_ASSERT(hash.lookup(5) == NULL);
        hash.removeAll();
        TESTS_ASSERT(hash.isEmpty());
    }

    // Growth, copy and assignment keep the contents
    void test_growCopy()
    {
        cHash<uint32, uint32> hash(4);
        for (uint32 i = 0; i < 1000; i++)
        {
            hash.append(i * 3, i);
        }
        TESTS_ASSERT_EQUAL(hash.getSize(), 1000);
        cHash<uint32, uint32> copy(hash);
        cHash<uint32, uint32> assigned(2);
        assigned = hash;
        hash.remove(0);
        for (uint32 i = 0; i < 1000; i++)
        {
            TESTS_ASSERT_EQUAL(copy[i * 3], i);
            TESTS_ASSERT_EQUAL(assigned[i * 3], i);
        }
        TESTS_ASSERT_EQUAL(copy.getSize(), 1000);
        TESTS_ASSERT_EQUAL(assigned.keys().length(), 1000);
        TESTS_ASSERT(!hash.hasKey(0));
        // removeAll returns to the initial size and the table works again
        assigned.removeAll();
        TESTS_ASSERT(assigned.isEmpty());
        assigned.append(1, 1);
        TESTS_ASSERT_EQUAL(assigned[1], 1);
    }

    void test_big()
    {
        const uint32 N = 1000000;
        cHash<uint64, uint32> hash;
        uint64 start = cOS::getProcessCpuMicroseconds();
        for (uint32 i = 0; i < N; i++)
        {
            hash.append((uint64)i * 1000003ULL + 17, i);
        }
        uint appendMs = (uint)((cOS::getProcessCpuMicroseconds() - start) / 1000);
        cout << "cHash: 10^6 uint64 appends took " << appendMs << " ms (cpu)"
             << endl;
        TESTS_ASSERT_EQUAL(hash.getSize(), N);
        for (uint32 i = 0; i < N; i += 7)
        {
            const uint32* v = hash.lookup((uint64)i * 1000003ULL + 17);
            TESTS_ASSERT(v != NULL && *v == i);
        }
        TESTS_ASSERT(hash.lookup(1) == NULL);
        TESTS_ASSERT_EQUAL(hash.keys().length(), N);
        for (uint32 i = 0; i < N; i += 2)
        {
            hash.remove((uint64)i * 1000003ULL + 17);
        }
        TESTS_ASSERT_EQUAL(hash.getSize(), N / 2);
        TESTS_ASSERT(!hash.hasKey(17));
        TESTS_ASSERT(hash.hasKey(1000003ULL + 17));
        TESTS_ASSERT_EQUAL(hash.keys().length(), N / 2);
    }

    void test_bigStrings()
    {
        const uint32 N = 20000;
        cHash<cString, uint32> hash;
        for (uint32 i = 0; i < N; i++)
        {
            hash.append(cString("name_") + cString(i), i);
        }
        TESTS_ASSERT_EQUAL(hash.getSize(), N);
        for (uint32 i = 0; i < N; i++)
        {
            TESTS_ASSERT_EQUAL(hash[cString("name_") + cString(i)], i);
        }
        TESTS_ASSERT(hash.lookup(cString("name_x")) == NULL);
        TESTS_ASSERT_EQUAL(hash.keys().length(), N);
    }

    // Growing relinks nodes: no key or value is copied
    void test_noCopyOnGrow()
    {
        // The per-append copy count of a table which never grows
        cHash<CountedKey, CountedValue> flat(1024);
        countedCopies = 0;
        countedKeyCopies = 0;
        for (uint i = 0; i < 64; i++)
        {
            flat.append(CountedKey(i), CountedValue(i));
        }
        uint valueCopies = countedCopies;
        uint keyCopies = countedKeyCopies;

        // The same appends with several doublings copy exactly as much
        cHash<CountedKey, CountedValue> hash(2);
        countedCopies = 0;
        countedKeyCopies = 0;
        for (uint i = 0; i < 64; i++)
        {
            hash.append(CountedKey(i), CountedValue(i));
        }
        TESTS_ASSERT_EQUAL(countedCopies, valueCopies);
        TESTS_ASSERT_EQUAL(countedKeyCopies, keyCopies);
        for (uint i = 0; i < 64; i++)
        {
            TESTS_ASSERT_EQUAL(hash[CountedKey(i)].m_value, i);
        }
    }

    // Perform the test
    virtual void test()
    {
        // Start the tests.
        test_hash();
        test_oldOrder();
        test_grownOrder();
        test_lookup();
        test_growCopy();
        test_noCopyOnGrow();
        test_bigStrings();
        test_big();
    };

    // Return the name of the module
    virtual cString getName() { return __FILE__; }
};


// Instance test object
cTestHash g_globalTestHash;

