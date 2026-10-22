function trace = digitize_curve(image, calibration, options)
%DIGITIZE_CURVE Colour-mask a horizontal/vertical, linear/log calibrated plot.
if nargin < 3, options = struct(); end
if isfield(options, 'root'), root = ev_project_root(options.root);
elseif ischar(image) || isstring(image), root = ev_project_root(image);
else, root = ev_project_root(); end
source = 'pixel_array';
if ischar(image) || isstring(image)
    imageFile = java.io.File(char(image));
    if ~imageFile.isAbsolute(), imageFile = java.io.File(ev_project_path(root,image)); end
    sourcePath = char(imageFile.getCanonicalPath());
    source = strrep(sourcePath(numel(root)+2:end), filesep, '/');
    if ~strcmp(sourcePath, ev_project_path(root, source)), error('evolver:path', 'Image is outside project.'); end
    [pixels, map, alpha] = imread(sourcePath);
    if ~isempty(map), error('evolver:image', 'Convert indexed images to RGB before tracing.'); end
else, pixels = image; alpha = []; end
if isinteger(pixels), rgb = uint8(round(double(pixels) * (255/double(intmax(class(pixels))))));
elseif islogical(pixels), rgb = uint8(pixels)*255;
else
    if any(~isfinite(pixels(:))) || any(pixels(:)<0 | pixels(:)>1), error('evolver:image', 'Floating RGB pixels must be in [0,1].'); end
    rgb = uint8(round(pixels*255));
end
if ismatrix(rgb), rgb = repmat(rgb, 1, 1, 3); end
if ndims(rgb) ~= 3 || size(rgb,3) ~= 3, error('evolver:image', 'An RGB image is required.'); end
[height, width, ~] = size(rgb);
if ~isfield(options, 'color'), error('evolver:color', 'An explicit RGB curve color is required.'); end
color = double(options.color(:).');
if numel(color) ~= 3 || any(~isfinite(color)) || any(color<0 | color>255), error('evolver:color', 'RGB must contain three finite values in [0,255].'); end
if all(color<=1), color = color*255; end
tolerance = getOption(options, 'tolerance', 30); step = getOption(options, 'columnStep', 1);
if ~isscalar(tolerance) || ~isfinite(tolerance) || tolerance<0 || ~isscalar(step) || ~isfinite(step) || step<1 || step~=fix(step), error('evolver:options', 'Invalid tolerance or columnStep.'); end
validateAxis(calibration.x, 1, width, height); validateAxis(calibration.y, 2, width, height);
if abs(diff(calibration.x.pixels(:,2)))>1 || abs(diff(calibration.y.pixels(:,1)))>1, error('evolver:calibration', 'Axes must be horizontal/vertical; deskew first.'); end
range = getOption(options, 'xRange', sort(calibration.x.values));
if numel(range)~=2 || any(~isfinite(range)) || range(1)>=range(2), error('evolver:options', 'xRange must increase.'); end
mask = sum((double(rgb)-reshape(color,1,1,3)).^2,3)<=tolerance^2;
if ~isempty(alpha), mask = mask & alpha>0; end
lo = max(1,ceil(min(calibration.y.pixels(:,2)))); hi = min(height,floor(max(calibration.y.pixels(:,2))));
mask(1:lo-1,:) = false; mask(hi+1:end,:) = false;
columns = []; rows = []; xs = [];
for col = max(1,ceil(min(calibration.x.pixels(:,1)))):step:min(width,floor(max(calibration.x.pixels(:,1))))
    x = mapAxis(col,calibration.x,1); if x<range(1) || x>range(2), continue; end
    selected = find(mask(:,col)); if isempty(selected), continue; end
    columns(end+1) = col; rows(end+1) = median(selected); xs(end+1) = x; %#ok<AGROW>
end
if numel(xs)<2, error('evolver:trace', 'Fewer than two curve columns match.'); end
ys = mapAxis(rows,calibration.y,2); trace = table(xs(:),ys(:),'VariableNames',{'x','y'});
trace.Properties.VariableUnits = {getOption(calibration.x,'unit','unspecified'),getOption(calibration.y,'unit','unspecified')};
metadata = struct('source',source,'advisory',true,'approval','pending', ...
    'pixel_rows',rows,'pixel_columns',columns,'reference_status','not_provided');
digest = java.security.MessageDigest.getInstance('SHA-256'); digest.update(typecast(rgb(:),'int8'));
metadata.source_pixel_sha256 = lower(reshape(dec2hex(typecast(digest.digest(),'uint8'),2).',1,[]));
metadata.source_pixel_size = size(rgb);
metadata.mask = struct('color',color,'tolerance',tolerance,'xRange',range,'columnStep',step);
if isfield(calibration,'text_reference')
    reference = calibration.text_reference;
    if ~isscalar(reference.x) || ~isscalar(reference.y) || ~isfinite(reference.x) || ~isfinite(reference.y), error('evolver:reference','Text reference must be finite.'); end
    [orderedX,order] = sort(xs); actual = interp1(orderedX,ys(order),reference.x,'linear',NaN);
    if ~isfinite(actual), error('evolver:reference','Text reference is outside trace range.'); end
    metadata.reference_status = 'compared'; metadata.text_reference = reference;
    metadata.reference_value = actual; metadata.reference_error = actual-reference.y;
end
trace.Properties.UserData = metadata;
relative = char(getOption(options,'outDir','figures/trace')); overwrite = getOption(options,'overwrite',false);
files = {'trace.csv','trace.csv.json','calibration.json','overlay.png'};
for i=1:numel(files)
    path = ev_project_path(root,fullfile(relative,files{i}));
    if isfile(path) && ~overwrite, error('evolver:overwrite','Trace output exists: %s',path); end
end
overlay = rgb;
for i=1:numel(rows)
    r = max(1,round(rows(i))-1):min(height,round(rows(i))+1);
    c = max(1,columns(i)-1):min(width,columns(i)+1);
    overlay(r,c,1)=0; overlay(r,c,2)=255; overlay(r,c,3)=255;
end
ev_write_table(trace,fullfile(relative,'trace.csv'),root,overwrite,metadata);
stored = calibration; stored.trace_metadata = metadata;
ev_write_json(ev_project_path(root,fullfile(relative,'calibration.json')),stored,overwrite);
path = ev_project_path(root,fullfile(relative,'overlay.png'));
temporary = [tempname(fileparts(path)) '.png']; cleanup = onCleanup(@() removeTemporary(temporary));
imwrite(overlay,temporary);
moveOptions = javaArray('java.nio.file.CopyOption',double(overwrite));
if overwrite, moveOptions(1)=javaMethod('valueOf','java.nio.file.StandardCopyOption','REPLACE_EXISTING'); end
javaMethod('move','java.nio.file.Files',java.io.File(temporary).toPath(),java.io.File(path).toPath(),moveOptions);
clear cleanup
end
function value = getOption(options,name,fallback)
if isfield(options,name), value=options.(name); else, value=fallback; end
end
function validateAxis(axis,component,width,height)
if ~isequal(size(axis.pixels),[2,2]) || numel(axis.values)~=2 || any(~isfinite(axis.pixels(:))) || any(~isfinite(axis.values)) || ...
        any(axis.pixels(:,1)<1 | axis.pixels(:,1)>width) || any(axis.pixels(:,2)<1 | axis.pixels(:,2)>height) || ...
        diff(axis.pixels(:,component))==0 || diff(axis.values)==0
    error('evolver:calibration','Each axis needs two distinct finite pixel/value references inside the image.');
end
scale = getOption(axis,'scale','linear');
if ~ismember(scale,{'linear','log'}) || (strcmp(scale,'log') && any(axis.values<=0)), error('evolver:calibration','Invalid axis scale or nonpositive log reference.'); end
end
function value = mapAxis(pixel,axis,component)
values = double(axis.values); logarithmic = strcmp(getOption(axis,'scale','linear'),'log');
if logarithmic, values=log10(values); end
value = values(1)+(pixel-axis.pixels(1,component))/diff(axis.pixels(:,component))*diff(values);
if logarithmic, value=10.^value; end
end
function removeTemporary(path)
if isfile(path), delete(path); end
end
