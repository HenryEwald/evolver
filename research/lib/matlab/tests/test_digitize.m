function tests = test_digitize
tests = functiontests(localfunctions);
end
function setup(test)
root=tempname; mkdir(root); test.TestData.root=root;
fid=fopen(fullfile(root,'research.json'),'w'); fprintf(fid,'%s','{"kind":"evolver-research-project","format_version":1,"id":"trace-test","targets":[]}'); fclose(fid);
end
function teardown(test)
root=char(java.io.File(test.TestData.root).getCanonicalPath()); prefix=[char(java.io.File(tempdir).getCanonicalPath()) filesep];
assert(startsWith(lower(root),lower(prefix)),'Cleanup must stay under tempdir.');
if isfolder(root),rmdir(root,'s');end
end
function testKnownPlot(test)
root=test.TestData.root; path=fullfile(root,'curve.png');
f=figure('Visible','off','Color','white','PaperUnits','inches','PaperPosition',[0,0,10,8],'PaperSize',[10,8]); cleanup=onCleanup(@()close(f));
axes('Parent',f,'Units','normalized','Position',[.1,.1,.8,.8]);
x=linspace(0,1,2001); plot(x,.2+.6*x.^2,'Color',[1,0,0],'LineWidth',2); xlim([0,1]);ylim([0,1]);
print(f,path,'-dpng','-r100'); clear cleanup
image=imread(path); test.verifyEqual(size(image,1),800);test.verifyEqual(size(image,2),1000);
calibration.x=struct('pixels',[100,720;900,720],'values',[0,1],'scale','linear','unit','s');
calibration.y=struct('pixels',[100,720;100,80],'values',[0,1],'scale','linear','unit','m');
calibration.text_reference=struct('x',.5,'y',.35,'citation','synthetic y=0.2+0.6*x^2');
options=struct('root',root,'outDir','figures/known','color',[255,0,0],'tolerance',60,'columnStep',2);
trace=digitize_curve(path,calibration,options);
error=max(abs(trace.y-(.2+.6*trace.x.^2)));
fprintf('DIGITIZE_MAX_ERROR %.17g FIXED_LIMIT 0.005\n',error);
test.verifyLessThan(error,.005); test.verifyGreaterThan(height(trace),300);
test.verifyTrue(isfile(fullfile(root,'figures','known','overlay.png')));
test.verifyLessThan(abs(trace.Properties.UserData.reference_error),.005);
test.verifyError(@()digitize_curve(path,calibration,options),'evolver:overwrite');
options.outDir='figures/relative'; relativeTrace=digitize_curve('curve.png',calibration,options);
test.verifyEqual(relativeTrace.x,trace.x); test.verifyEqual(relativeTrace.y,trace.y);
end
function testLogAndRefusals(test)
root=test.TestData.root; image=uint8(255*ones(101,101,3));
for col=1:101,image(102-col,col,1)=255;image(102-col,col,2:3)=0;end
calibration.x=struct('pixels',[1,101;101,101],'values',[1,100],'scale','log');
calibration.y=struct('pixels',[1,101;1,1],'values',[1,100],'scale','log');
options=struct('root',root,'outDir','figures/log','color',[1,0,0],'tolerance',1,'columnStep',5,'xRange',[1,100]);
trace=digitize_curve(image,calibration,options);test.verifyEqual(trace.x,trace.y,'AbsTol',1e-12);
calibration.x.values=[0,100];test.verifyError(@()digitize_curve(image,calibration,options),'evolver:calibration');
test.verifyError(@()ev_project_path(root,'../outside/overlay.png'),'evolver:path');
end
