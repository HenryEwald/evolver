function result = chapter5_steady(p,root)
% Eq5.1 in SI; expose conflicting source geometry rather than fitting it.
inch=0.0254; bend=15*inch*p.scale; post=3*bend; arc=pi*bend/2;
breaks=[0 post post+arc post+arc+bend post+2*arc+bend];
height=2*inch*p.scale; nu=p.mu_Pa_s/p.rho_kg_m3;
perimeterMode='total_corners';
if isfield(p,'perimeter_mode'), perimeterMode=p.perimeter_mode; end
assert(ismember(perimeterMode,{'total_corners','equation53'}),'Unknown perimeter interpretation');
cases=struct([]); curves=table();
for v=1:numel(p.geometry_variants)
 variant=p.geometry_variants{v};
 for j=1:numel(p.initial_radii_in)
  initial=p.initial_radii_in(j)*inch; R=initial; X=[]; Y=[];
  reason='outlet'; eventIndex=0; warningId='';
  for segment=1:4
   rhs=@(x,r) derivative(x,r,segment,variant);
   opts=odeset('RelTol',p.ode_rel_tol,'AbsTol',p.ode_abs_tol_m, ...
    'MaxStep',breaks(end)*p.max_step_fraction,'Events',@(x,r) stop(x,r,segment));
   lastwarn('');
   [x,y,~,~,ie]=ode45(rhs,breaks(segment:segment+1),R,opts);
   [~,warningId]=lastwarn;
   if isempty(X), X=x; Y=y; else, X=[X;x(2:end)]; Y=[Y;y(2:end)]; end %#ok<AGROW>
   R=y(end);
   if ~isempty(ie)
    eventIndex=ie(end); reasons={'radius_stop','denominator_zero'}; reason=reasons{eventIndex}; break
   elseif x(end)<breaks(segment+1)
    reason='solver_terminated'; break
   end
  end
  assert(all(isfinite(X)) && all(isfinite(Y)) && all(Y>0),'Invalid solution');
  s=struct('geometry',variant,'initial_radius_in',p.initial_radii_in(j), ...
   'end_x_in',X(end)/inch,'end_radius_in',Y(end)/inch,'outlet_x_in',breaks(end)/inch, ...
   'termination',reason,'event_index',eventIndex,'warning_id',warningId, ...
   'minimum_radius_m',min(Y),'minimum_dRdx',min(diff(Y)./diff(X)), ...
   'maximum_dRdx',max(diff(Y)./diff(X)),'points',numel(X));
  cases=[cases;s]; %#ok<AGROW>
  t=table(repmat(string(variant),numel(X),1),repmat(p.initial_radii_in(j),numel(X),1), ...
    X/inch,Y/inch,'VariableNames',{'geometry','initial_radius','x','radius'});
  curves=[curves;t]; %#ok<AGROW>
 end
end
curves.Properties.VariableUnits={'1','in','in','in'};
ev_write_table(curves,['data/tables/' p.target '.csv'],root);
f=figure('Visible','off'); clean=onCleanup(@() close(f));
for v=1:numel(p.geometry_variants)
 subplot(1,2,v); hold on;
 for j=1:numel(p.initial_radii_in)
  selected=curves.geometry==string(p.geometry_variants{v}) & curves.initial_radius==p.initial_radii_in(j);
  plot(curves.x(selected),curves.radius(selected),'DisplayName',sprintf('R0 %.5g in',p.initial_radii_in(j)));
 end
 xlabel('Distance x (in)'); ylabel('Fillet radius (in)'); title(p.geometry_variants{v},'Interpreter','none'); grid on;
end
relative=['figures/' p.target '/replication.png']; destination=ev_project_path(root,relative);
assert(~isfile(destination),'Refuse figure overwrite');
if ~isfolder(fileparts(destination)), mkdir(fileparts(destination)); end
exportgraphics(f,destination,'Resolution',150);
result=struct('status','partial','metrics',struct(),'figures',{{relative}}, ...
 'cases',cases,'interpretation',{p.interpretation},'review','pending', ...
 'solver',struct('name','ode45','RelTol',p.ode_rel_tol,'AbsTol_m',p.ode_abs_tol_m, ...
 'radius_stop_m',p.radius_stop_m,'geometry_breakpoints_m',breaks));
% Source prose is insufficient to choose R5.3 exact metric references.
% Empty metrics cannot establish a target match.
 function [z,slope]=geometry(x,segment,variant)
  if strcmp(variant,'figure55')
   if segment==1, z=0; slope=0;
   elseif segment==2, theta=(x-post)/bend; z=-bend*sin(theta); slope=-cos(theta);
   elseif segment==3, z=-bend; slope=0;
   else, theta=(x-breaks(4))/bend; z=-bend*cos(theta); slope=sin(theta);
   end
  else
   if segment==1, z=0; slope=0;
   elseif segment==2, theta=(x-post)/bend; z=bend*(cos(theta)-1); slope=-sin(theta);
   elseif segment==3, z=-bend; slope=0;
   else, theta=(x-breaks(4))/bend; z=-bend+bend*(cos(theta)-1); slope=-sin(theta);
   end
  end
 end
 function [A,dA,s]=section(r,segment)
  count=1; if segment==1, count=8; end
  k=count*(1-pi/4); A=k*r.^2; dA=2*k*r;
  s=count*min(2*r,r+height);
  if strcmp(perimeterMode,'equation53'), s=min(2*r,r+height); end
 end
 function denominator=denom(r,segment)
  [A,dA,~]=section(r,segment);
  denominator=dA-(p.sigma_N_m/p.rho_kg_m3)/p.Q_m3_s^2*A.^3./r.^2;
 end
 function d=derivative(x,r,segment,variant)
  [A,~,s]=section(r,segment); [z,slope]=geometry(x,segment,variant);
  if strcmp(p.mode,'uniform'), projection=p.uniform_acceleration_m_s2*slope;
  else, projection=-3*p.omega_rad_s^2*z*slope; end
  d=((2*nu/p.Q_m3_s)*s.^2+projection/p.Q_m3_s^2*A.^3)/denom(r,segment);
 end
 function [value,terminal,direction]=stop(~,r,segment)
  value=[r-p.radius_stop_m;denom(r,segment)]; terminal=[1;1]; direction=[-1;0];
 end
end
