// V12: an error inside a procedure body
define errarr real[2]
procedure put_one(integer ii)
{
   print ii;
   errarr[ii] := 1;     // index 3 is out of bounds
}
put_one(3)
print 77
