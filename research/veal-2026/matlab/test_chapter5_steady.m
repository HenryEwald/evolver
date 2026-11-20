function tests=test_chapter5_steady
% Check numerical implementation independently of thesis agreement.
tests=functiontests(localfunctions);
end
function testCenterPostIntegral(testCase)
root=ev_project_root(mfilename('fullpath'));
p=ev_read_inputs('R5.1',root);
r=jsondecode(fileread(ev_project_path(root,'data/results/R5.1.result.json')));
nu=p.mu_Pa_s/p.rho_kg_m3; k=8*(1-pi/4); inch=0.0254;
% In this region s=16R and projection=0, so integrate dx/dR analytically.
alpha=2*k; beta=(p.sigma_N_m/p.rho_kg_m3)*k^3/p.Q_m3_s^2;
gamma=2*nu/p.Q_m3_s*16^2;
critical=(alpha/beta)^(1/3);
observed=0;
for j=1:numel(r.cases)
 c=r.cases(j);
 if c.end_x_in>=45, continue; end
 R0=c.initial_radius_in*inch; R1=c.end_radius_in*inch;
 expected=(alpha*log(R1/R0)-beta*(R1^3-R0^3)/3)/gamma;
 verifyEqual(testCase,c.end_x_in*inch,expected,'RelTol',1e-6);
 verifyEqual(testCase,R1,critical,'RelTol',1e-6);
 verifyEqual(testCase,c.termination,'denominator_zero');
 verifyGreaterThan(testCase,R1,p.radius_stop_m);
 observed=observed+1;
end
verifyEqual(testCase,observed,20);
end
function testPartialEvidenceIsNotMatch(testCase)
root=ev_project_root(mfilename('fullpath'));
for target={'R5.1','R5.2','R5.3'}
 r=jsondecode(fileread(ev_project_path(root,['data/results/' target{1} '.result.json'])));
 verifyEqual(testCase,r.status,'partial');
 verifyEmpty(testCase,fieldnames(r.metrics));
 verifyEqual(testCase,r.review,'pending');
 verifyEqual(testCase,r.solver.radius_stop_m,1e-6);
 verifyEqual(testCase,r.producer.tool,'matlab');
end
end
function testEquation53CenterPostIntegral(testCase)
root=ev_project_root(mfilename('fullpath'));
p=ev_read_inputs('R5.1-equation53',root);
[T,~]=ev_read_table('data/tables/R5.1-equation53.csv',root);
nu=p.mu_Pa_s/p.rho_kg_m3; k=8*(1-pi/4); inch=0.0254;
alpha=2*k; beta=(p.sigma_N_m/p.rho_kg_m3)*k^3/p.Q_m3_s^2;
gamma=2*nu/p.Q_m3_s*2^2;
for v=1:numel(p.geometry_variants)
 for j=1:numel(p.initial_radii_in)
  rows=string(T.geometry)==string(p.geometry_variants{v}) & ...
      T.initial_radius==p.initial_radii_in(j) & T.x<=45 & T.x>0;
  x=T.x(rows)*inch; radii=T.radius(rows)*inch;
  R0=p.initial_radii_in(j)*inch;
  oracle=(alpha*log(radii/R0)-beta*(radii.^3-R0^3)/3)/gamma;
  verifyNotEmpty(testCase,x);
  verifyEqual(testCase,x,oracle,'AbsTol',1e-6*45*inch);
 end
end
end
