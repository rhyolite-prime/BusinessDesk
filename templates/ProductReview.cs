using System;
using System.ComponentModel.DataAnnotations;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class ProductReview: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    public Guid BranchId { get; set; }
    
    [MaxLength(100)]
    public string BranchName { get; set; }
    
    public Guid ItemId { get; set; }
    [MaxLength(100)]
    public string ItemName { get; set; }
    
    [MaxLength(80)]
    public string CustomerName { get; set; }
    
    [MaxLength(15)]
    public string CustomerPhoneNo { get; set; }
    
    [MaxLength(100)]
    public string CustomerEmail { get; set; }
    
    [MaxLength(100)]
    public string Title { get; set; }
    
    [MaxLength(350)]
    public string ReviewText { get; set; }
    
    [MaxLength(350)]
    public string ReplyText { get; set; }
    
    public int Rating { get; set; }
    
    public bool IsApproved { get; set; }
    
    public int TenantId { get; set; }
}