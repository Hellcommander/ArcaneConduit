beasts=[
 ('SummonWolf','SilverWolf','Silver Wolf',0x87d,135,'.38f','ThornquillRat','1.1f'),
 ('SummonBear','GrizzlyBear','Grizzly Bear',0x880,280,'.54f','BurrowbackIronfeeder','1.05f'),
 ('CallDrake','EmberDrake','Ember Drake',0x883,245,'.58f','MycohydraStrider','.62f')]
beast_names=['Flux'+b[1] for b in beasts]
beast_routes=[(a,g,h,'Flux'+b,f) for a,b,c,e,i,f,g,h in beasts]
