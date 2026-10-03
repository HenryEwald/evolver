set body target 1  // @author 90e21cd4-58ec-4653-aa39-a5d3f37713f7

column_color := {  // @author e32cb600-70a6-4140-9130-5ff93243ec4b
  set facet frontcolor green where frontcolor==blue;  // @author 304fddcb-6574-4cd1-97e7-7a381a7094ee
  set facet backcolor green where backcolor==blue;  // @author 4076ebfa-f10b-4c9c-b1f5-6dd9182827dd
  set facet frontcolor red where frontcolor==cyan;  // @author 31473908-c1f0-48b4-b5a6-7315d7cadd11
  set facet backcolor red where backcolor==cyan;  // @author 0e560ec8-3ad1-4482-825e-11412a86a9d2
  set facet frontcolor lightgray where frontcolor==darkgray;  // @author 041166f7-fe9f-4f26-a1bb-a968690450e0
  set facet backcolor lightgray where backcolor==darkgray;  // @author d3c9d53a-13d9-45e2-a24c-bbda68164ff4
  set facet frontcolor magenta where frontcolor==brown;  // @author ad1f28c9-0286-4c8e-b7cd-0a04f3bed549
  set facet backcolor magenta where backcolor==brown;  // @author 36b6688e-4aa6-471f-9a8b-7c33ff91ee96
}  // @author e32cb600-70a6-4140-9130-5ff93243ec4b

dodecs := show facet ff where max(ff.body,id==1 or id==2)  // @author d099c213-d9b6-4871-a160-96145aef26b5 body 0d911e88-3943-4b00-9d4e-4b9f4b8cb90b

column1 := show facet ff where max(ff.body,id==3 or id==4)  // @author 63e2384b-8293-4cb4-8191-ba7385b3541a body ced54343-593b-404b-869e-c2627c8b5bd6

column2 := show facet ff where max(ff.body,id==5 or id==6)  // @author 3bbbfdca-9acb-4b70-a711-0f5fb3308cdc body 8108bf3d-00f9-424a-a66a-7305613772a4

column3 := show facet ff where max(ff.body,id==7 or id==8)  // @author 2c4f156a-d0e9-4cf4-b43c-4fe0caabbbb5 body bc8673ca-5818-4b10-8f4c-9e9727f0a87f

bunch := transform_expr "abc"  // @author 1163cc8c-85e2-4207-a656-b3099b80197f body d2cf3764-c80c-4b9f-a8db-4246d831f59f

lots := transform_expr "abcdef"  // @author cb94563c-e472-4846-ae8f-5957eb3749b8 body 38b3d73f-d0fd-42c1-b2a9-3f2dcfe197fb

few := transforms off  // @author e8039ed9-de27-4beb-bad7-a734bf7fba20 body 39d59968-e38b-4f3a-b639-08d4c00187b7

all := show facet  // @author 777b9101-fb6b-4c23-85f4-89db4320c723 body 2b68a555-67f8-48c9-9e06-4211ab70936e

gogo := {  // @author 0f69c93d-35fd-43dc-986a-58a630187e31
  g 5;  // @author 225a8b90-1394-4dc9-86c6-56050f87f918
  r;  // @author 1daaf348-e73e-471f-959a-0ff694e4b880
  g 5;  // @author 27cb064b-9db9-429b-a239-4086e7ce6749
  hessian;  // @author b609be06-dcee-4b75-a689-904eb2ad6c1f
  r;  // @author 0d714d75-227b-45d9-8f25-175884eae03b
  g 5;  // @author 315a4025-d998-4953-9f78-bbc1e1c080b9
  hessian;  // @author fcbf85c0-44ba-4a09-9dc2-b9f3f35e7d15
}  // @author 0f69c93d-35fd-43dc-986a-58a630187e31

