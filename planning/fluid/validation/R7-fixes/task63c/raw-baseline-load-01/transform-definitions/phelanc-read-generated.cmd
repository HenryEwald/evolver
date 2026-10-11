set body target 1  // @author fec0f0a6-49c5-4602-b6e1-6f516618a98e

column_color := {  // @author c523eb56-174b-452f-a817-a5f9923768e1
  set facet frontcolor green where frontcolor==blue;  // @author 9efba56a-1dbb-46d3-8c24-9b0c338d5524
  set facet backcolor green where backcolor==blue;  // @author b17f8562-6cd8-47ae-aac3-466ddda48351
  set facet frontcolor red where frontcolor==cyan;  // @author 1a8c472b-7705-4767-b3ad-fd5a70669e1e
  set facet backcolor red where backcolor==cyan;  // @author 80981f4e-1566-40a0-84a8-bccc0f62a38e
  set facet frontcolor lightgray where frontcolor==darkgray;  // @author 46054d47-4f69-43c0-8a49-bcce3d59596f
  set facet backcolor lightgray where backcolor==darkgray;  // @author 1e6bad0c-3dbe-4832-bb0f-3cef9b220592
  set facet frontcolor magenta where frontcolor==brown;  // @author 9e3f7aeb-6a9d-4e8e-b1ab-7f52e625ad47
  set facet backcolor magenta where backcolor==brown;  // @author 2b876bf2-937a-4b0b-a74f-d2526d11b50f
}  // @author c523eb56-174b-452f-a817-a5f9923768e1

dodecs := show facet ff where max(ff.body,id==1 or id==2)  // @author af82fd8e-2891-4134-a6a6-4b1c2784c546 body 3deb24f2-f373-44aa-93b1-047badf70585

column1 := show facet ff where max(ff.body,id==3 or id==4)  // @author c1896d8a-da75-429f-9bcc-3930c4ff9af4 body 7f05f740-a538-4f80-8e9d-f8febd11afa4

column2 := show facet ff where max(ff.body,id==5 or id==6)  // @author b10388fb-400e-4149-87aa-e1a4f868581b body ee62b31d-c0c3-45a6-8626-abb9ac37e634

column3 := show facet ff where max(ff.body,id==7 or id==8)  // @author 34e76a49-ac9d-4678-84bd-b7a4465c0fae body a667cac8-10fb-4f99-bc00-fce806e8b6ee

bunch := transform_expr "abc"  // @author 3e251030-aded-40d0-b67a-38db8f1624dc body 7cd907bd-65dc-4e56-b195-f5dffa5b732e

lots := transform_expr "abcdef"  // @author a280e853-fd00-41ce-9294-a42f80bbef80 body 2b039847-538e-49cc-8485-46825e84b0fd

few := transforms off  // @author d75243a6-ab54-460f-8b14-7b23af736b69 body 6ac50359-151e-47d7-b1a0-eefd7b75d9a9

all := show facet  // @author a4f47c9d-4f93-44f7-b61f-b1c734fb526c body 17531916-e317-4c8a-a39b-dc861cdedca7

gogo := {  // @author 73147dc7-2469-4efa-a89f-f86cf72a315c
  g 5;  // @author 643f2339-6dfb-4f72-ae98-a280ec929c6e
  r;  // @author 112aae05-916b-4474-92c1-4e69374e3f2f
  g 5;  // @author 8131c825-708a-438c-ac27-da6e51f9caf0
  hessian;  // @author 5fca7585-bac0-4bef-a011-6ad9803ad793
  r;  // @author a5d9293f-d830-45a2-9e3b-4040b4c1940d
  g 5;  // @author aff343b6-caf7-403d-9055-d5852075f08a
  hessian;  // @author 0e96e0a5-c3f2-4b36-805d-552a21add8a1
}  // @author 73147dc7-2469-4efa-a89f-f86cf72a315c

