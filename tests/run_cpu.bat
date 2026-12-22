@echo off
rem converts random programs and compares the three ways of running them
cd /d %~dp0..
call "%~dp0..\env.bat"
python -X utf8 tests\test_cpu.py build\test || exit /b 1
cd build\test
set F=/nologo /std:c++20 /O2 /EHsc /MP /utf-8 /W1 /I..\..\runtime\include /I..\..\runtime\core /I..\gen /FIcompat.h
cl %F% /Fe:test_cpu.exe ..\..\tests\test_cpu.cpp ..\..\runtime\core\core.cpp test_*.cpp >cl.log 2>&1 || (type cl.log & exit /b 1)
cl %F% /DSF3_NATIVE /Fe:test_native.exe ..\..\tests\test_cpu.cpp ..\..\runtime\core\core.cpp ..\..\runtime\native\native.cpp >cl.log 2>&1 || (type cl.log & exit /b 1)
.\test_cpu.exe cases.bin || exit /b 1
echo machine code:
.\test_native.exe cases.bin --game test.sf3
