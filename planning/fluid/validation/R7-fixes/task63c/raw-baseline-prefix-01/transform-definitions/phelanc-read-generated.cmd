set body target 1  // @author 01ba9d76-3ca5-4e53-a55e-37a1d2bbb3a9

column_color := {  // @author 35fabbbf-a390-4441-8709-621ac5642e00
  set facet frontcolor green where frontcolor==blue;  // @author 51372b5b-7435-4f16-b4f0-fe8e5f50d827
  set facet backcolor green where backcolor==blue;  // @author a7ec52ce-6af9-4ac2-8da7-ad1970e095f0
  set facet frontcolor red where frontcolor==cyan;  // @author a29e5d25-9279-44c4-9562-32536b2c6966
  set facet backcolor red where backcolor==cyan;  // @author 8447419c-770e-45d1-813d-2b8242a8fc9e
  set facet frontcolor lightgray where frontcolor==darkgray;  // @author b1c1c660-c48a-434e-a55d-dee4210ed855
  set facet backcolor lightgray where backcolor==darkgray;  // @author 9aed2af2-5c41-4a44-8dfd-d496ea295bec
  set facet frontcolor magenta where frontcolor==brown;  // @author b64206be-ea82-4aea-a1a0-8924a1bc69aa
  set facet backcolor magenta where backcolor==brown;  // @author 71e387d0-384a-4d1c-ad2b-678515011f4a
}  // @author 35fabbbf-a390-4441-8709-621ac5642e00

dodecs := show facet ff where max(ff.body,id==1 or id==2)  // @author 01c30b60-3e57-4395-84fa-00cb91da692c body 8abe77db-ef1b-45bb-be27-73f305224d74

column1 := show facet ff where max(ff.body,id==3 or id==4)  // @author 262f6773-820f-45dc-a45e-3d37cba79f05 body 4fec0983-b752-4aae-835a-ce42414eade6

column2 := show facet ff where max(ff.body,id==5 or id==6)  // @author db4a1a36-6692-4a2b-a9c7-63bb29048dc3 body 5b744360-e042-474c-9add-03d8ba55dfb1

column3 := show facet ff where max(ff.body,id==7 or id==8)  // @author bb7ba365-8e98-40f7-9ba2-97511132b36d body 8207cd58-12d4-4412-a2d6-216e8ff32e48

bunch := transform_expr "abc"  // @author 4b4b1d67-e332-453c-b3dd-e148e2411ce0 body 27a7c37e-d990-48e3-be7a-ee8c04073ebb

lots := transform_expr "abcdef"  // @author 39990f11-dfe3-4d57-b77e-cc9ed7dfe126 body 33ef8dd6-74c3-4bb5-a2f7-658c5bc56f6b

few := transforms off  // @author 703bb818-9cb1-4957-8565-45f616b5d87a body 563084e1-373b-49f4-a3dc-8745e088f256

all := show facet  // @author 6ff36c69-cb15-4b3e-abad-b12c59828dc7 body ea9663dc-fefa-437f-b16b-d7db20abb55d

gogo := {  // @author 3cd42583-3cf8-4643-a48c-c2c0a76af3f8
  g 5;  // @author fb9cb902-22bf-4887-a485-c5b0c8cda961
  r;  // @author b872295b-72d0-45ed-9db4-5eee0dc9bb77
  g 5;  // @author da680a68-c0f1-413d-9d5f-3663be9745ab
  hessian;  // @author 7668b4fd-31c6-4505-be80-3a04fed7e6e8
  r;  // @author 8034fd7b-29a2-4eb6-a568-2545eb41ae45
  g 5;  // @author cae92bd4-45b6-47a8-b141-79c34766f916
  hessian;  // @author c194e4c9-df32-4ce1-a4e0-ad1d12c6e283
}  // @author 3cd42583-3cf8-4643-a48c-c2c0a76af3f8

