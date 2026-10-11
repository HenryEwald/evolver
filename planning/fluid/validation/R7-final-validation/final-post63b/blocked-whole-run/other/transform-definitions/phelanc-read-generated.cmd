set body target 1  // @author 77ab71c9-7242-4a2b-9940-b2f443f85925

column_color := {  // @author c322a7d4-ab60-4038-92e7-79734de9c54f
  set facet frontcolor green where frontcolor==blue;  // @author 5e767d9b-792f-4de3-9e52-79663c7d0074
  set facet backcolor green where backcolor==blue;  // @author fe2ad0e7-f492-4fa0-92bb-e3de5dad4717
  set facet frontcolor red where frontcolor==cyan;  // @author 712fa2ac-2ce8-46a7-8077-f7d94bc493e0
  set facet backcolor red where backcolor==cyan;  // @author 18d7a852-1601-4234-8a06-f59529e2d58d
  set facet frontcolor lightgray where frontcolor==darkgray;  // @author 50a038e9-b830-401d-b584-bcb379bc12ce
  set facet backcolor lightgray where backcolor==darkgray;  // @author b9b50114-356f-4c75-9b40-fbbacdbef419
  set facet frontcolor magenta where frontcolor==brown;  // @author 2eff9e4c-7c86-461a-86e3-5a5c2dae54ea
  set facet backcolor magenta where backcolor==brown;  // @author 22da37f8-f2b9-43ba-be16-e43ef377fde5
}  // @author c322a7d4-ab60-4038-92e7-79734de9c54f

dodecs := show facet ff where max(ff.body,id==1 or id==2)  // @author 4d195038-4ec9-4961-bdef-3c5680311077 body 5769257d-1528-48b4-99d2-f6b5c9e7882f

column1 := show facet ff where max(ff.body,id==3 or id==4)  // @author a3ff2c61-6448-46fd-851f-1f5fccedd933 body 64a2ce84-7e90-4ec1-82a1-846fbcd78966

column2 := show facet ff where max(ff.body,id==5 or id==6)  // @author ad2f91d5-dbe2-4bf6-b419-a67b5488c3f6 body 3960efec-0f70-472f-8b2a-73d7408d555d

column3 := show facet ff where max(ff.body,id==7 or id==8)  // @author 41aff79c-748f-4cb2-ba15-e2f6d12f4c01 body 54b29e6b-b8ae-4c57-8cb1-c64edb8733ec

bunch := transform_expr "abc"  // @author e8bfe743-4b04-4542-a2de-a9286cd0c9e6 body 27ea166c-7f56-4c9d-9fc0-bf6ed4bf7391

lots := transform_expr "abcdef"  // @author c717dffd-e633-44b9-8413-f703b33f6953 body 9399de71-1f59-42b4-b589-b566f5ae872e

few := transforms off  // @author d8bb71cb-dd43-492e-a417-6a076894b764 body 486b8591-d6d5-4bbf-8120-c661396e6bdb

all := show facet  // @author 145c0550-7353-493b-8fcb-610cab1ce1aa body e3ba943a-101e-42c6-be6c-582a0242755e

gogo := {  // @author e1e2a5a1-b392-4027-9c37-9e1617269fac
  g 5;  // @author 2c7962c3-346d-41b1-9fa4-a3a728443fcf
  r;  // @author 1065e929-367e-4024-904e-33190d78e515
  g 5;  // @author d655a984-af1d-418d-a7e1-0e9a197d68ac
  hessian;  // @author 78fb1936-c763-4ada-9341-7d3b6f8cf8f8
  r;  // @author 0c6c949c-55ec-4d29-a6df-f590ab4df78a
  g 5;  // @author a9226605-9e7d-433d-8b16-2db8d2c38f5b
  hessian;  // @author 82b4dde6-7bc1-40bd-acd5-ec75113d377a
}  // @author e1e2a5a1-b392-4027-9c37-9e1617269fac

