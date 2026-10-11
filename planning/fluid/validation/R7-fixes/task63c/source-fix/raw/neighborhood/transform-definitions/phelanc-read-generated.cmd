set body target 1  // @author e26272a0-d5c3-42d3-8b87-cc1d8bec55df

column_color := {  // @author 9f39bb91-5111-4892-9359-e6e01b6f85c1
  set facet frontcolor green where frontcolor==blue;  // @author f0f169b6-4fa0-47c7-85c1-6c0f9ff4ccd9
  set facet backcolor green where backcolor==blue;  // @author 66dc8c6f-6569-4530-b864-98edf7d81280
  set facet frontcolor red where frontcolor==cyan;  // @author 1835b0f6-6502-40d0-a55c-0d1286f0f21e
  set facet backcolor red where backcolor==cyan;  // @author d9f65461-9234-408b-bcf4-b56761c8a889
  set facet frontcolor lightgray where frontcolor==darkgray;  // @author 110addd0-0d53-46e8-91ec-d1756004276f
  set facet backcolor lightgray where backcolor==darkgray;  // @author 1fcb8cfa-a961-42f1-a1cd-3eb66ca2f67d
  set facet frontcolor magenta where frontcolor==brown;  // @author 7b8e08e1-cf50-49ac-8f49-9a3569dcbb17
  set facet backcolor magenta where backcolor==brown;  // @author 72761607-c603-472e-b14f-97188d642758
}  // @author 9f39bb91-5111-4892-9359-e6e01b6f85c1

dodecs := show facet ff where max(ff.body,id==1 or id==2)  // @author 23848664-ee26-47b9-bccd-74ec261994bd body ca54ae32-33d3-46be-a642-833ae4f5d4dc

column1 := show facet ff where max(ff.body,id==3 or id==4)  // @author d0dab416-8a3b-417c-aaf1-e9bee228ec0a body d779962a-f8c3-4f42-bcc7-1f32cba0399c

column2 := show facet ff where max(ff.body,id==5 or id==6)  // @author fc1ab687-072e-4664-9a6b-4c126fb90b4d body cc340f6e-a91e-4139-a6b6-67d47d865abf

column3 := show facet ff where max(ff.body,id==7 or id==8)  // @author 71ef0113-0a99-48ac-b499-2b69cee24623 body d29add54-2031-4b9a-bae1-e93a7ef6bf4c

bunch := transform_expr "abc"  // @author 200062c0-7c91-42ea-9a62-69623f71cc08 body eb0d3d82-a2b2-453c-aca5-f13da7381457

lots := transform_expr "abcdef"  // @author 8f21d61c-4b11-4100-84d3-699fe06016c0 body 3ce0ac8f-a0bd-4a15-9ef7-497a48513f42

few := transforms off  // @author 8a21b6d8-63d3-463a-b0ed-794847e79e7f body 449e385b-8a0c-467e-882e-f124b8b9941a

all := show facet  // @author 82839093-b54d-4a44-a667-68966720750f body 02472cd4-1e9f-4f3e-bea9-b7662bba965c

gogo := {  // @author 557b73ef-1fe2-46d6-92e0-52a0bb982478
  g 5;  // @author ec98fa13-2f8c-46b2-a3c8-8ef2d6b20039
  r;  // @author 477d8b5c-517c-4cc6-b883-4a735e24a513
  g 5;  // @author a09054d2-9f38-4686-93bf-c075e46e113a
  hessian;  // @author fa3b77f8-9d26-4178-b3c9-da28cd0e676b
  r;  // @author 6aa9db1a-359d-46ce-9ce5-ae5522c265b5
  g 5;  // @author aab22dd7-d9f6-4547-b162-c0e856bb958e
  hessian;  // @author 02a9e649-98b7-47f1-a0a1-c94b3d9efe56
}  // @author 557b73ef-1fe2-46d6-92e0-52a0bb982478

