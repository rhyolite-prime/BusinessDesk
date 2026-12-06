using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.ComponentModel.DataAnnotations.Schema;

namespace RhyolitePos.Models;

public class FlexConnectSetup : Abp.Domain.Entities.Auditing.FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    [MaxLength(100)]
    public string VendorName { get; set; }
     
    [MaxLength(200)]
    public string EndPointBaseUrl { get; set; }
    [MaxLength(500)]
    public string Description { get; set; }
    [MaxLength(15)]
    [RegularExpression("^(get|post|put|patch|delete)$", ErrorMessage = "Invalid HTTP Method. Accepted values are 'get', 'post', 'put', 'patch', 'delete'.")]
    public string HttpMethod { get; set; }
    [MaxLength(30)]
    [RegularExpression("^(no-auth|basic-auth|bearer-token|jwt-bearer|oauth2)$", ErrorMessage = "Invalid Authentication Mode.")]
    public string AuthenticationMode { get; set; } //basic auth, bearer token, none
    [MaxLength(1500)]
    public string BearerToken { get; set; }
    [MaxLength(64)]
    public string Username { get; set; }
    [MaxLength(64)]
    public string Password { get; set; }
    
    [MaxLength(10)]
    [RegularExpression("^(live|test)$", ErrorMessage = "Invalid Integration Mode. Accepted values are 'live' or 'test'.")]
    public string IntegrationMode { get; set; }
    
    [MaxLength(50)]
    public string Category { get; set; }
    [MaxLength(550)]
    public string LogoUrl { get; set; }
    [MaxLength(20)]
    public string Protocol { get; set; }
    public bool IsActive { get; set; }
    public bool IsInbuilt { get; set; }
    [Column(TypeName = "jsonb")] public List<string> Scopes { get; set; } // supplier notification, customer notification, branch notification, campaigns
    [Column(TypeName = "jsonb")] public List<FlexConnectDictionary> RequestParams { get; set; }
    [Column(TypeName = "jsonb")] public List<FlexConnectDictionary> Headers { get; set; }
    [Column(TypeName = "jsonb")] public List<FlexConnectDictionary> RequestBody { get; set; }

    /// <summary>
    /// Determines whether API responses should be saved as history for this FlexConnect setup.
    /// </summary>
    public bool SaveResponseToHistory { get; set; }

    public int TenantId { get; set; }
    
}